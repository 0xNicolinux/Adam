#include "gpu/frame.hpp"

#include <volk.h>
#include <vulkan/vulkan_core.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>

#include <span>
#include <utility>
#include <vector>

#include "base/image.hpp"
#include "gpu/barriers.hpp"
#include "gpu/commands.hpp"
#include "gpu/device.hpp"
#include "gpu/graph.hpp"
#include "gpu/types.hpp"
#include "gpu/vulkan.hpp"

namespace adam {
namespace {

constexpr VkDeviceSize chunkSize = 1U << 20U;
constexpr VkDeviceSize alignment = 16;

VkImageUsageFlags usageOf(Format format) {
  return format == Format::depth ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT
                                 : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
}

VkRenderingAttachmentInfo attachment(const Target& target, const ImagePool::Entry& entry) {
  VkRenderingAttachmentInfo info{.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
                                 .imageView = entry.texture.view,
                                 .imageLayout = entry.use.layout,
                                 .loadOp = VK_ATTACHMENT_LOAD_OP_LOAD,
                                 .storeOp = VK_ATTACHMENT_STORE_OP_STORE};
  if (target.clear) {
    info.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    std::memcpy(&info.clearValue, target.clear->data(), sizeof(*target.clear));
  }
  return info;
}

}  // namespace

ImagePool::~ImagePool() {
  for (const auto& entry : entries_) device_.destroy(entry->texture);
}

std::vector<ImagePool::Entry*> ImagePool::prepare(const Graph& graph) {
  std::vector<Entry*> found;
  for (const auto& entry : entries_) entry->wanted = false;
  for (const GraphImage& image : graph.images()) {
    const auto same = std::ranges::find_if(entries_, [&](const auto& entry) {
      return !entry->wanted && entry->name == image.name && entry->texture.extent == image.extent &&
             entry->texture.format == image.format;
    });
    if (same == entries_.end()) {
      entries_.push_back(std::make_unique<Entry>(
          image.name, device_.createTexture(image.extent, image.format, usageOf(image.format))));
      found.push_back(entries_.back().get());
    } else {
      found.push_back(same->get());
    }
    found.back()->wanted = true;
    // Sem kept, o conteúdo do quadro passado não interessa, mas é preciso esperar quem ainda o usa.
    if (!image.kept) found.back()->use.layout = VK_IMAGE_LAYOUT_UNDEFINED;
  }
  if (std::ranges::any_of(entries_, [](const auto& entry) { return !entry->wanted; })) {
    check(vkDeviceWaitIdle(device_.handle), "a placa parou de responder");
    std::erase_if(entries_, [&](const auto& entry) {
      if (!entry->wanted) device_.destroy(entry->texture);
      return !entry->wanted;
    });
  }
  return found;
}

Frame::Frame(Device& d, const Resources& r) : device(d), resources(r) {
  const VkCommandPoolCreateInfo pool{.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
                                     .queueFamilyIndex = device.family};
  check(vkCreateCommandPool(device.handle, &pool, nullptr, &pool_), "não consegui preparar o quadro");
  const VkCommandBufferAllocateInfo allocate{.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
                                             .commandPool = pool_,
                                             .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
                                             .commandBufferCount = 1};
  check(vkAllocateCommandBuffers(device.handle, &allocate, &commands), "não consegui preparar o quadro");
  const VkFenceCreateInfo fence{.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO,
                                .flags = VK_FENCE_CREATE_SIGNALED_BIT};
  check(vkCreateFence(device.handle, &fence, nullptr, &done), "não consegui preparar o quadro");
  const VkSemaphoreCreateInfo semaphore{.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
  check(vkCreateSemaphore(device.handle, &semaphore, nullptr, &acquired), "não consegui preparar o quadro");
}

Frame::~Frame() {
  for (const Buffer& chunk : chunks_) device.destroy(chunk);
  vkDestroySemaphore(device.handle, acquired, nullptr);
  vkDestroyFence(device.handle, done, nullptr);
  vkDestroyCommandPool(device.handle, pool_, nullptr);
}

void Frame::wait() const {
  check(vkWaitForFences(device.handle, 1, &done, VK_TRUE, UINT64_MAX), "a placa parou de responder");
}

void Frame::begin() {
  wait();
  // O maior pedaço basta para o próximo quadro, se ele for parecido com este.
  while (chunks_.size() > 1) {
    device.destroy(chunks_.front());
    chunks_.erase(chunks_.begin());
  }
  used_ = 0;
  check(vkResetCommandPool(device.handle, pool_, 0), "não consegui recomeçar o quadro");
  const VkCommandBufferBeginInfo info{.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
                                      .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
  check(vkBeginCommandBuffer(commands, &info), "não consegui recomeçar o quadro");
}

std::uint64_t Frame::upload(std::span<const std::byte> bytes) {
  const VkDeviceSize start = (used_ + alignment - 1) / alignment * alignment;
  if (chunks_.empty() || start + bytes.size() > chunks_.back().size) {
    const VkDeviceSize last = chunks_.empty() ? chunkSize / 2 : chunks_.back().size;
    chunks_.push_back(device.createBuffer(std::max<VkDeviceSize>(last * 2, bytes.size()),
                                          VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, true));
    used_ = 0;
    return upload(bytes);
  }
  const Buffer& chunk = chunks_.back();
  if (!bytes.empty()) std::memcpy(chunk.mapped + start, bytes.data(), bytes.size());
  used_ = start + bytes.size();
  return chunk.address + start;
}

void Frame::run(const Graph& graph, std::vector<ImagePool::Entry*> graphImages) {
  images = std::move(graphImages);
  vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, device.layout, 0, 1, &device.set, 0,
                          nullptr);
  for (const Pass& pass : graph.passes()) runPass(pass);
}

void Frame::runPass(const Pass& pass) {
  Barriers barriers;
  const auto use = [&](GraphTexture texture, const ImageUse& next) {
    ImagePool::Entry& entry = *images[texture.index];
    barriers.change(entry.texture.handle, aspectOf(entry.texture.format), entry.use, next);
  };
  for (const GraphTexture texture : pass.reads) use(texture, uses::sampled);
  for (const Target& target : pass.colors) use(target.texture, uses::colorTarget);
  if (pass.depth) use(pass.depth->texture, uses::depthTarget);
  barriers.flush(commands);

  if (device.debug) {
    const VkDebugUtilsLabelEXT label{.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_LABEL_EXT,
                                     .pLabelName = pass.name.c_str()};
    vkCmdBeginDebugUtilsLabelEXT(commands, &label);
  }
  Extent extent;
  if (pass.depth) extent = images[pass.depth->texture.index]->texture.extent;
  if (!pass.colors.empty()) extent = images[pass.colors.front().texture.index]->texture.extent;
  VkRenderingInfo info{.sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
                       .renderArea = {{0, 0}, {extent.width, extent.height}},
                       .layerCount = 1};
  std::vector<VkRenderingAttachmentInfo> colors;
  colors.reserve(pass.colors.size());
  for (const Target& target : pass.colors) {
    colors.push_back(attachment(target, *images[target.texture.index]));
  }
  info.colorAttachmentCount = static_cast<std::uint32_t>(colors.size());
  info.pColorAttachments = colors.data();
  VkRenderingAttachmentInfo depth{};
  if (pass.depth) {
    depth = attachment(*pass.depth, *images[pass.depth->texture.index]);
    info.pDepthAttachment = &depth;
  }
  vkCmdBeginRendering(commands, &info);
  Commands list(*this);
  list.area({.width = extent.width, .height = extent.height});
  pass.draw(list);
  vkCmdEndRendering(commands);
  if (device.debug) vkCmdEndDebugUtilsLabelEXT(commands);
}

}  // namespace adam
