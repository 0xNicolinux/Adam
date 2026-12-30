#include "gpu/solids.hpp"

#include <volk.h>
#include <vulkan/vulkan_core.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <vector>

#include "gpu/device.hpp"
#include "gpu/graph.hpp"
#include "gpu/types.hpp"
#include "gpu/vulkan.hpp"

namespace adam {
namespace {

constexpr VkDeviceSize solidStep = 256;  // onde uma árvore pode começar

VkDeviceSize rounded(VkDeviceSize size, VkDeviceSize step) { return (size + step - 1) / step * step; }

VkAccelerationStructureGeometryKHR geometryOf(const Triangles& from) {
  VkAccelerationStructureGeometryKHR out{.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR,
                                         .geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR};
  out.geometry.triangles = {.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR,
                            .vertexFormat = VK_FORMAT_R32G32B32_SFLOAT,
                            .vertexData = {.deviceAddress = from.vertices},
                            .vertexStride = from.stride,
                            .maxVertex = from.corners - 1,
                            .indexType = VK_INDEX_TYPE_UINT32,
                            .indexData = {.deviceAddress = from.indices}};
  return out;
}

VkAccelerationStructureGeometryKHR geometryOf(VkDeviceAddress instances) {
  VkAccelerationStructureGeometryKHR out{.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR,
                                         .geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR};
  out.geometry.instances = {.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR,
                            .data = {.deviceAddress = instances}};
  return out;
}

VkAccelerationStructureBuildGeometryInfoKHR infoOf(VkAccelerationStructureTypeKHR type,
                                                   const VkAccelerationStructureGeometryKHR& geometry,
                                                   bool quick) {
  return {.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR,
          .type = type,
          .flags = flags(quick ? VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_BUILD_BIT_KHR
                               : VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR),
          .mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR,
          .geometryCount = 1,
          .pGeometries = &geometry};
}

VkAccelerationStructureBuildSizesInfoKHR sizesOf(const Device& device,
                                                 const VkAccelerationStructureBuildGeometryInfoKHR& info,
                                                 std::uint32_t count) {
  VkAccelerationStructureBuildSizesInfoKHR out{
      .sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
  vkGetAccelerationStructureBuildSizesKHR(device.handle, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR,
                                          &info, &count, &out);
  return out;
}

VkDeviceAddress addressOf(const Device& device, VkAccelerationStructureKHR solid) {
  const VkAccelerationStructureDeviceAddressInfoKHR info{
      .sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR,
      .accelerationStructure = solid};
  return vkGetAccelerationStructureDeviceAddressKHR(device.handle, &info);
}

VkAccelerationStructureKHR makeHandle(const Device& device, VkAccelerationStructureTypeKHR type,
                                      VkDeviceSize size, VkBuffer memory, VkDeviceSize start) {
  const VkAccelerationStructureCreateInfoKHR info{
      .sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR,
      .buffer = memory,
      .offset = start,
      .size = size,
      .type = type};
  VkAccelerationStructureKHR out = VK_NULL_HANDLE;
  check(vkCreateAccelerationStructureKHR(device.handle, &info, nullptr, &out), "a cena para os raios");
  return out;
}

void wait(VkCommandBuffer commands, VkPipelineStageFlags2 from, VkAccessFlags2 made, VkPipelineStageFlags2 to,
          VkAccessFlags2 wanted) {
  const VkMemoryBarrier2 barrier{.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2,
                                 .srcStageMask = from,
                                 .srcAccessMask = made,
                                 .dstStageMask = to,
                                 .dstAccessMask = wanted};
  const VkDependencyInfo info{
      .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO, .memoryBarrierCount = 1, .pMemoryBarriers = &barrier};
  vkCmdPipelineBarrier2(commands, &info);
}

constexpr VkPipelineStageFlags2 building = VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR;
constexpr VkAccessFlags2 built = VK_ACCESS_2_ACCELERATION_STRUCTURE_WRITE_BIT_KHR;
constexpr VkAccessFlags2 followed = VK_ACCESS_2_ACCELERATION_STRUCTURE_READ_BIT_KHR;

}  // namespace

RaySolid makeSolid(const Device& device, const Triangles& triangles) {
  const VkAccelerationStructureGeometryKHR geometry = geometryOf(triangles);
  const auto info = infoOf(VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR, geometry, false);
  const VkDeviceSize size = sizesOf(device, info, triangles.count).accelerationStructureSize;
  RaySolid out{.memory = device.createBuffer(size,
                                             flags(VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR,
                                                   VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT),
                                             false)};
  out.handle =
      makeHandle(device, VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR, size, out.memory.handle, 0);
  out.address = addressOf(device, out.handle);
  return out;
}

Buffer recordSolids(const Device& device, VkCommandBuffer commands, std::span<const SolidWork> works) {
  std::vector<VkAccelerationStructureGeometryKHR> geometries;
  std::vector<VkAccelerationStructureBuildGeometryInfoKHR> infos;
  std::vector<VkAccelerationStructureBuildRangeInfoKHR> ranges;
  std::vector<const VkAccelerationStructureBuildRangeInfoKHR*> lists;
  // Os ponteiros de um para o outro não podem mudar de lugar.
  geometries.reserve(works.size());
  ranges.reserve(works.size());
  VkDeviceSize needed = 0;
  for (const SolidWork& work : works) {
    geometries.push_back(geometryOf(work.triangles));
    ranges.push_back({.primitiveCount = work.triangles.count});
    lists.push_back(&ranges.back());
    infos.push_back(infoOf(VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR, geometries.back(), work.quick));
    infos.back().dstAccelerationStructure = work.target;
    // Por enquanto, só a distância até o começo do rascunho.
    infos.back().scratchData.deviceAddress = needed;
    needed +=
        rounded(sizesOf(device, infos.back(), work.triangles.count).buildScratchSize, device.scratchStep);
  }
  const Buffer scratch = device.createBuffer(
      needed + device.scratchStep,
      flags(VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT), false);
  const VkDeviceAddress start = rounded(scratch.address, device.scratchStep);
  for (auto& info : infos) info.scratchData.deviceAddress += start;
  vkCmdBuildAccelerationStructuresKHR(commands, static_cast<std::uint32_t>(infos.size()), infos.data(),
                                      lists.data());
  wait(commands, building, built, building | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, followed);
  return scratch;
}

RaisedScene::~RaisedScene() {
  clear();
  for (const Buffer& buffer : {shapes_, whole_, scratch_, instances_}) device_.destroy(buffer);
}

void RaisedScene::clear() {
  for (const VkAccelerationStructureKHR handle : handles_)
    vkDestroyAccelerationStructureKHR(device_.handle, handle, nullptr);
  for (const Buffer& buffer : spent_) device_.destroy(buffer);
  handles_.clear();
  spent_.clear();
  address_ = 0;
}

void RaisedScene::grow(Buffer& buffer, VkDeviceSize size, VkBufferUsageFlags usage, bool mapped) const {
  if (buffer.size >= size) return;
  device_.destroy(buffer);
  buffer = device_.createBuffer(size + (size / 2), usage | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, mapped);
}

VkAccelerationStructureKHR RaisedScene::place(VkAccelerationStructureTypeKHR type, VkDeviceSize size,
                                              const Buffer& memory, VkDeviceSize start) {
  handles_.push_back(makeHandle(device_, type, size, memory.handle, start));
  return handles_.back();
}

// As malhas que mudam de forma a cada quadro: quem segue ossos.
std::vector<VkDeviceAddress> RaisedScene::shape(VkCommandBuffer commands, const Raise& raise,
                                                std::span<const Buffer> buffers,
                                                std::span<const Buffer> memories) {
  if (raise.shaped.empty()) return {};
  std::vector<SolidWork> works;
  std::vector<VkDeviceSize> starts, sizes;
  VkDeviceSize whole = 0;
  for (const ShapedSolid& from : raise.shaped) {
    const Triangles triangles{
        .vertices = memories[from.vertices.index].address + from.start,
        .indices = buffers[from.indices.index].address + (from.first * sizeof(std::uint32_t)),
        .stride = from.stride,
        .corners = from.corners,
        .count = from.count / 3};
    const VkAccelerationStructureGeometryKHR geometry = geometryOf(triangles);
    const auto info = infoOf(VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR, geometry, true);
    works.push_back({.triangles = triangles, .quick = true});
    starts.push_back(whole);
    sizes.push_back(sizesOf(device_, info, triangles.count).accelerationStructureSize);
    whole += rounded(sizes.back(), solidStep);
  }
  grow(shapes_, whole, VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR);
  std::vector<VkDeviceAddress> out;
  out.reserve(works.size());
  for (std::size_t i = 0; i < works.size(); ++i) {
    works[i].target = place(VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR, sizes[i], shapes_, starts[i]);
    out.push_back(addressOf(device_, works[i].target));
  }
  wait(commands, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
       building | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT);
  spent_.push_back(recordSolids(device_, commands, works));
  return out;
}

void RaisedScene::build(VkCommandBuffer commands, const Raise& raise, std::span<const RaySolid> solids,
                        std::span<const Buffer> buffers, std::span<const Buffer> memories) {
  const std::vector<VkDeviceAddress> shaped = shape(commands, raise, buffers, memories);
  std::vector<VkAccelerationStructureInstanceKHR> list;
  list.reserve(raise.placed.size());
  for (const PlacedSolid& placed : raise.placed) {
    VkAccelerationStructureInstanceKHR one{};
    static_assert(sizeof(one.transform) == sizeof(placed.rows));
    std::memcpy(&one.transform, &placed.rows, sizeof(placed.rows));
    one.instanceCustomIndex = placed.number & 0xffffffU;
    one.mask = 0xff;
    one.flags = flags(placed.solid ? VK_GEOMETRY_INSTANCE_FORCE_OPAQUE_BIT_KHR
                                   : VK_GEOMETRY_INSTANCE_FORCE_NO_OPAQUE_BIT_KHR) &
                0xffU;
    one.accelerationStructureReference =
        placed.shaped ? shaped.at(*placed.shaped) : solids[placed.shape.index].address;
    list.push_back(one);
  }
  if (list.empty()) return;
  const auto bytes = std::as_bytes(std::span(list));
  grow(instances_, bytes.size(), VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR, true);
  std::memcpy(instances_.mapped, bytes.data(), bytes.size());
  const VkAccelerationStructureGeometryKHR geometry = geometryOf(instances_.address);
  auto info = infoOf(VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR, geometry, false);
  const auto count = static_cast<std::uint32_t>(list.size());
  const auto sizes = sizesOf(device_, info, count);
  grow(whole_, sizes.accelerationStructureSize, VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR);
  grow(scratch_, sizes.buildScratchSize + device_.scratchStep, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
  info.dstAccelerationStructure =
      place(VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR, sizes.accelerationStructureSize, whole_, 0);
  info.scratchData.deviceAddress = rounded(scratch_.address, device_.scratchStep);
  const VkAccelerationStructureBuildRangeInfoKHR range{.primitiveCount = count};
  const VkAccelerationStructureBuildRangeInfoKHR* const ranges = &range;
  vkCmdBuildAccelerationStructuresKHR(commands, 1, &info, &ranges);
  wait(commands, building, built, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, followed);
  address_ = addressOf(device_, info.dstAccelerationStructure);
}

}  // namespace adam
