#include "gpu/gpu.hpp"

#include <vk_mem_alloc.h>
#include <volk.h>
#include <vulkan/vulkan_core.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "base/error.hpp"
#include "base/image.hpp"
#include "base/meter.hpp"
#include "gpu/barriers.hpp"
#include "gpu/device.hpp"
#include "gpu/frame.hpp"
#include "gpu/graph.hpp"
#include "gpu/pipeline.hpp"
#include "gpu/solids.hpp"
#include "gpu/swapchain.hpp"
#include "gpu/types.hpp"
#include "gpu/vulkan.hpp"
#include "plataforma/window.hpp"

namespace adam {
namespace {

// Do lado de fora do módulo, falha do Vulkan é um Error.
template <class Work>
auto attempt(Work work) -> Result<std::invoke_result_t<Work>> {
  try {
    if constexpr (std::is_void_v<std::invoke_result_t<Work>>) {
      work();
      return {};
    } else {
      return work();
    }
  } catch (const VulkanError& error) {
    return std::unexpected(Error{error.what()});
  }
}

VkImageSubresourceLayers wholeImage(std::uint32_t level = 0) {
  return {VK_IMAGE_ASPECT_COLOR_BIT, level, 0, 1};
}

// Quantos bytes um tamanho da imagem ocupa.
std::size_t bytesOf(Extent level, Format format) {
  if (format == Format::color) return std::size_t{level.width} * level.height * 4;
  if (format == Format::hdr) return std::size_t{level.width} * level.height * 8;
  return std::size_t{(level.width + 3) / 4} * ((level.height + 3) / 4) * packedBlock;
}

std::vector<Extent> halvesOf(Extent extent) {
  std::vector<Extent> out = {extent};
  while (out.back() != Extent{1, 1})
    out.push_back({std::max(out.back().width / 2, 1U), std::max(out.back().height / 2, 1U)});
  return out;
}

std::vector<VkBufferImageCopy> regionsOf(std::span<const Extent> levels, Format format) {
  std::vector<VkBufferImageCopy> out;
  out.reserve(levels.size());
  VkDeviceSize start = 0;
  for (const Extent level : levels) {
    out.push_back({.bufferOffset = start,
                   .imageSubresource = wholeImage(static_cast<std::uint32_t>(out.size())),
                   .imageExtent = {level.width, level.height, 1}});
    start += bytesOf(level, format);
  }
  return out;
}

VkOffset3D corner(Extent extent) {
  return {static_cast<std::int32_t>(extent.width), static_cast<std::int32_t>(extent.height), 1};
}

}  // namespace

std::size_t packedBytes(Extent extent) {
  std::size_t sum = 0;
  for (const Extent level : halvesOf(extent)) sum += bytesOf(level, Format::packedColor);
  return sum;
}

struct Staged::Data {
  Data(const Device& owner, std::span<const std::byte> bytes, std::vector<Extent> sizes,
       Format kind = Format::color)
      : device(owner),
        buffer(owner.createBuffer(bytes.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true)),
        levels(std::move(sizes)),
        format(kind) {
    std::ranges::copy(bytes, buffer.mapped);
  }
  Data(const Data&) = delete;
  Data& operator=(const Data&) = delete;
  ~Data() { device.destroy(buffer); }

  const Device& device;
  Buffer buffer;
  std::vector<Extent> levels;  // vazio se não for uma imagem
  Format format;
};

std::size_t Staged::size() const { return data_->buffer.size; }

struct Gpu::Impl {
  explicit Impl(const GpuOptions& options)
      : window(options.window),
        device(options.window, options.validate, options.rays),
        pool(device),
        memories(device),
        swapchain(device),
        frames{{{device, resources, options.times ? &stopwatch : nullptr},
                {device, resources, options.times ? &stopwatch : nullptr}}} {
    const Image white{.extent = {1, 1}, .rgba = {255, 255, 255, 255}};
    (void)addTexture(staged({&white, 1}));
  }
  // Vai do temporário para uma imagem ou para um buffer.
  struct Copy {
    Staged::Known from;
    VkImage image = VK_NULL_HANDLE;
    VkBuffer buffer = VK_NULL_HANDLE;
  };
  // Destrói o que guarda quando o quadro que o segura termina.
  template <class Thing>
  struct Retired {
    Retired(Device& owner, Thing old) : device(owner), thing(old) {}
    Retired(const Retired&) = delete;
    Retired& operator=(const Retired&) = delete;
    ~Retired() { device.destroy(thing); }
    Device& device;
    Thing thing;
  };
  static constexpr VkDeviceSize maxWaiting = VkDeviceSize{256} << 20U;

  Impl(const Impl&) = delete;
  Impl& operator=(const Impl&) = delete;

  ~Impl() {
    vkDeviceWaitIdle(device.handle);
    for (const VkPipeline pipeline : resources.pipelines.all())
      vkDestroyPipeline(device.handle, pipeline, nullptr);
    for (const Buffer& buffer : resources.buffers) device.destroy(buffer);
    for (const Frame& frame : frames)
      for (const Frame::Fetched& one : frame.fetched) device.destroy(one.buffer);
    for (const Texture& texture : resources.textures) device.destroy(texture);
    for (const RaySolid& solid : resources.solids) device.destroy(solid);
  }

  [[nodiscard]] Staged::Known staged(std::span<const Image> images) const {
    std::vector<std::byte> bytes;
    std::vector<Extent> levels;
    std::size_t size = 0;
    for (const Image& image : images) size += image.rgba.size();
    bytes.reserve(size);
    levels.reserve(images.size());
    for (const Image& image : images) {
      const auto own = std::as_bytes(std::span(image.rgba));
      bytes.insert(bytes.end(), own.begin(), own.end());
      levels.push_back(image.extent);
    }
    return std::make_shared<const Staged::Data>(device, bytes, std::move(levels));
  }

  TextureId addTexture(Staged::Known staged) {
    const Texture texture =
        device.createTexture(staged->levels.front(), staged->format, VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                             static_cast<std::uint32_t>(staged->levels.size()));
    resources.textures.push_back(texture);
    addCopy({.from = std::move(staged), .image = texture.handle});
    return {texture.slot};
  }

  BufferId addBuffer(Staged::Known staged) {
    const Buffer buffer = device.createBuffer(
        staged->buffer.size,
        flags(VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
              VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT) |
            device.treeInput(),
        false);
    const std::uint32_t index =
        freeBuffers.empty() ? static_cast<std::uint32_t>(resources.buffers.size()) : freeBuffers.back();
    if (freeBuffers.empty()) {
      resources.buffers.push_back(buffer);
    } else {
      freeBuffers.pop_back();
      resources.buffers[index] = buffer;
    }
    addCopy({.from = std::move(staged), .buffer = buffer.handle});
    return {index};
  }

  void addCopy(Copy copy) {
    waiting += copy.from->buffer.size;
    copies.push_back(std::move(copy));
    if (waiting <= maxWaiting) return;
    // Muita coisa antes do primeiro quadro: vai já, para não guardar tudo em dobro.
    device.runNow([&](VkCommandBuffer commands) { recordCopies(commands); });
    copies.clear();
    waiting = 0;
  }

  // As cópias pedidas desde o último quadro, todas de uma vez.
  void recordCopies(VkCommandBuffer commands) const {
    if (copies.empty()) return;
    std::vector<ImageUse> now(copies.size());
    const auto changeAll = [&](const ImageUse& wanted) {
      Barriers barriers;
      for (std::size_t i = 0; i < copies.size(); ++i) {
        if (copies[i].image != VK_NULL_HANDLE)
          barriers.change(copies[i].image, VK_IMAGE_ASPECT_COLOR_BIT, now[i], wanted);
      }
      barriers.flush(commands);
    };
    changeAll(uses::copyTarget);
    for (const Copy& copy : copies) {
      const Buffer& from = copy.from->buffer;
      if (copy.image == VK_NULL_HANDLE) {
        const VkBufferCopy region{.size = from.size};
        vkCmdCopyBuffer(commands, from.handle, copy.buffer, 1, &region);
        continue;
      }
      const std::vector<VkBufferImageCopy> regions = regionsOf(copy.from->levels, copy.from->format);
      vkCmdCopyBufferToImage(commands, from.handle, copy.image, uses::copyTarget.layout,
                             static_cast<std::uint32_t>(regions.size()), regions.data());
    }
    changeAll(uses::sampled);
    const VkMemoryBarrier2 written{.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2,
                                   .srcStageMask = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
                                   .srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT,
                                   .dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
                                   .dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT};
    const VkDependencyInfo info{
        .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO, .memoryBarrierCount = 1, .pMemoryBarriers = &written};
    vkCmdPipelineBarrier2(commands, &info);
  }

  void removeTexture(TextureId texture) {
    const auto found = std::ranges::find(resources.textures, texture.index, &Texture::slot);
    if (texture.index == 0 || found == resources.textures.end()) return;
    retired.push_back(std::make_shared<const Retired<Texture>>(device, *found));
    resources.textures.erase(found);
  }

  void removeBuffer(BufferId buffer) {
    Buffer& old = resources.buffers.at(buffer.index);
    retired.push_back(std::make_shared<const Retired<Buffer>>(device, std::exchange(old, {})));
    freeBuffers.push_back(buffer.index);
  }

  SolidId addSolid(const SolidSpec& spec) {
    if (!device.traces) throw VulkanError("esta placa não segue raios");
    const Triangles triangles{
        .vertices = resources.buffers.at(spec.vertices.index).address,
        .indices = resources.buffers.at(spec.indices.index).address + (spec.first * sizeof(std::uint32_t)),
        .stride = spec.stride,
        .corners = spec.corners,
        .count = spec.count / 3};
    const RaySolid solid = makeSolid(device, triangles);
    solids.push_back({.target = solid.handle, .triangles = triangles});
    const auto hole = std::ranges::find(resources.solids, VkAccelerationStructureKHR{}, &RaySolid::handle);
    const SolidId id{static_cast<std::uint32_t>(hole - resources.solids.begin())};
    if (hole == resources.solids.end()) {
      resources.solids.push_back(solid);
    } else {
      *hole = solid;
    }
    return id;
  }

  void removeSolid(SolidId id) {
    RaySolid& old = resources.solids.at(id.index);
    std::erase_if(solids, [&](const SolidWork& work) { return work.target == old.handle; });
    retired.push_back(std::make_shared<const Retired<RaySolid>>(device, std::exchange(old, {})));
  }

  // Grava as cópias no quadro e deixa com ele o que só pode sumir quando a placa o terminar.
  void settle(Frame& frame) {
    recordCopies(frame.commands);
    if (!solids.empty()) {
      retired.push_back(std::make_shared<const Retired<Buffer>>(
          device, recordSolids(device, frame.commands, std::exchange(solids, {}))));
    }
    for (Copy& copy : copies) retired.push_back(std::move(copy.from));
    frame.kept = std::exchange(retired, {});
    copies.clear();
    waiting = 0;
  }

  // Leva a imagem pronta para a da janela, sem mudar nenhum pixel se o tamanho for o mesmo.
  void copyToWindow(VkCommandBuffer commands, const Texture& output, ImageUse& shown) const {
    Barriers barriers;
    barriers.change(swapchain.image(), VK_IMAGE_ASPECT_COLOR_BIT, shown, uses::copyTarget);
    barriers.flush(commands);
    VkImageBlit region{.srcSubresource = wholeImage(), .dstSubresource = wholeImage()};
    region.srcOffsets[1] = corner(output.extent);
    region.dstOffsets[1] = corner(swapchain.extent());
    const VkFilter filter = output.extent == swapchain.extent() ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
    vkCmdBlitImage(commands, output.handle, uses::copySource.layout, swapchain.image(), shown.layout, 1,
                   &region, filter);
  }

  static void copyToBuffer(VkCommandBuffer commands, VkImage image, Extent extent, const Buffer& buffer) {
    const VkBufferImageCopy region{.imageSubresource = wholeImage(),
                                   .imageExtent = {extent.width, extent.height, 1}};
    vkCmdCopyImageToBuffer(commands, image, uses::copySource.layout, buffer.handle, 1, &region);
    const VkMemoryBarrier2 barrier{.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2,
                                   .srcStageMask = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
                                   .srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT,
                                   .dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT,
                                   .dstAccessMask = VK_ACCESS_2_HOST_READ_BIT};
    const VkDependencyInfo info{
        .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO, .memoryBarrierCount = 1, .pMemoryBarriers = &barrier};
    vkCmdPipelineBarrier2(commands, &info);
  }

  void submit(const Frame& frame, bool show) const {
    const VkSemaphoreSubmitInfo wait{.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
                                     .semaphore = frame.acquired,
                                     .stageMask = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT};
    const VkSemaphoreSubmitInfo signal{.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
                                       .semaphore = show ? swapchain.finished() : VK_NULL_HANDLE,
                                       .stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT};
    const VkCommandBufferSubmitInfo commands{.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO,
                                             .commandBuffer = frame.commands};
    const VkSubmitInfo2 info{.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2,
                             .waitSemaphoreInfoCount = show ? 1U : 0U,
                             .pWaitSemaphoreInfos = &wait,
                             .commandBufferInfoCount = 1,
                             .pCommandBufferInfos = &commands,
                             .signalSemaphoreInfoCount = show ? 1U : 0U,
                             .pSignalSemaphoreInfos = &signal};
    check(vkResetFences(device.handle, 1, &frame.done), "não consegui enviar o quadro");
    check(vkQueueSubmit2(device.queue, 1, &info, frame.done), "a placa recusou o quadro");
  }

  // Copia para a memória comum, trocando azul e vermelho se a janela os guarda ao contrário.
  void readBack(const Buffer& buffer, Extent extent, bool swapped, Image& capture) const {
    check(vmaInvalidateAllocation(device.allocator, buffer.memory, 0, VK_WHOLE_SIZE),
          "não consegui ler a captura");
    capture.extent = extent;
    capture.rgba.resize(std::size_t{extent.width} * extent.height * 4);
    std::memcpy(capture.rgba.data(), buffer.mapped, capture.rgba.size());
    for (std::size_t i = 0; i < capture.rgba.size(); i += 4) {
      if (swapped) std::swap(capture.rgba[i], capture.rgba[i + 2]);
      capture.rgba[i + 3] = 255;
    }
  }

  // Copia o que o plano pediu para a memória comum, que deliver() lê quando este quadro voltar.
  void fetch(Frame& frame, const Graph& graph, const std::vector<ImagePool::Entry*>& images) {
    for (const Fetch& one : graph.fetches()) {
      ImagePool::Entry& from = *images[one.texture.index];
      Barriers barriers;
      barriers.change(from.texture.handle, VK_IMAGE_ASPECT_COLOR_BIT, from.use, uses::copySource);
      barriers.flush(frame.commands);
      const Extent extent = from.texture.extent;
      const Buffer buffer = device.createBuffer(VkDeviceSize{extent.width} * extent.height * 4,
                                                VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
      copyToBuffer(frame.commands, from.texture.handle, extent, buffer);
      frame.fetched.push_back({.buffer = buffer, .extent = extent, .give = one.give});
    }
  }
  // Só depois de begin(), que esperou a placa.
  void deliver(Frame& frame) {
    for (const Frame::Fetched& one : std::exchange(frame.fetched, {})) {
      Image image;
      readBack(one.buffer, one.extent, false, image);
      device.destroy(one.buffer);
      one.give(std::move(image));
    }
  }

  void ready() {
    const Meter::Lap lap(meter, "espera antes dos botões");
    frames.at(next).wait();
  }

  template <class Work>
  void watched(Work work) {
    try {
      work();
    } catch (const LostError& error) {
      lost = true;
      throw VulkanError(std::string(error.what()) + ". A placa de vídeo parou ou foi reiniciada. " +
                        device.fault());
    }
  }

  void draw(const Graph& graph, std::optional<GraphTexture> output, Image* capture) {
    Frame& frame = frames.at(next);
    next = (next + 1) % frames.size();
    {
      const Meter::Lap lap(meter, "espera pela placa");
      frame.begin();
    }
    deliver(frame);
    {
      const Meter::Lap lap(meter, "cópias");
      settle(frame);
    }
    std::vector<ImagePool::Entry*> images;
    std::vector<Buffer> filled;
    {
      const Meter::Lap lap(meter, "imagens do quadro");
      std::vector<Texture> oldImages;
      std::vector<Buffer> oldMemories;
      images = pool.prepare(graph, oldImages);
      filled = memories.prepare(graph, oldMemories);
      // Vão com o próximo quadro: quando ele terminar, nenhum anterior ainda as usa.
      for (const Texture& old : oldImages)
        retired.push_back(std::make_shared<const Retired<Texture>>(device, old));
      for (const Buffer& old : oldMemories)
        retired.push_back(std::make_shared<const Retired<Buffer>>(device, old));
    }
    {
      const Meter::Lap lap(meter, "passadas");
      frame.run(graph, images, std::move(filled));
      fetch(frame, graph, images);
    }
    const Meter::Lap lap(meter, "entrega, com a espera pela janela");
    if (output) {
      finish(frame, *images[output->index], capture);
    } else {
      check(vkEndCommandBuffer(frame.commands), "não consegui gravar o quadro");
      submit(frame, false);
    }
    device.checkMessages();
  }

  // Leva a imagem pronta à janela e a capture, conforme o caso, e envia o quadro.
  void finish(Frame& frame, ImagePool::Entry& result, Image* capture) {
    Barriers barriers;
    barriers.change(result.texture.handle, VK_IMAGE_ASPECT_COLOR_BIT, result.use, uses::copySource);
    barriers.flush(frame.commands);
    const bool show = window != nullptr && swapchain.acquire(frame.acquired, window->pixels());
    if (capture != nullptr && window != nullptr && !(show && swapchain.readable())) {
      throw VulkanError("a janela não deixa ler o que mostra; ela está visível?");
    }
    ImageUse shown = uses::acquired;
    if (show) copyToWindow(frame.commands, result.texture, shown);
    Buffer copy;
    const Extent extent = show ? swapchain.extent() : result.texture.extent;
    if (capture != nullptr) {
      copy = device.createBuffer(VkDeviceSize{extent.width} * extent.height * 4,
                                 VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
      if (show) {
        barriers.change(swapchain.image(), VK_IMAGE_ASPECT_COLOR_BIT, shown, uses::copySource);
        barriers.flush(frame.commands);
      }
      copyToBuffer(frame.commands, show ? swapchain.image() : result.texture.handle, extent, copy);
    }
    if (show) {
      barriers.change(swapchain.image(), VK_IMAGE_ASPECT_COLOR_BIT, shown, uses::shown);
      barriers.flush(frame.commands);
    }
    check(vkEndCommandBuffer(frame.commands), "não consegui gravar o quadro");
    submit(frame, show);
    if (show) swapchain.present();
    if (capture != nullptr) {
      frame.wait();
      readBack(copy, extent, show && swapchain.format() == VK_FORMAT_B8G8R8A8_UNORM, *capture);
      device.destroy(copy);
    }
  }

  const Window* window;
  Device device;
  Resources resources;
  std::vector<std::uint32_t> freeBuffers;
  std::vector<Copy> copies;                          // esperam o próximo quadro
  VkDeviceSize waiting = 0;                          // quantos bytes elas têm
  std::vector<SolidWork> solids;                     // esperam a cópia dos triângulos delas
  std::vector<std::shared_ptr<const void>> retired;  // o que saiu de uso desde o último quadro
  ImagePool pool;
  MemoryPool memories;
  Swapchain swapchain;
  Stopwatch stopwatch;
  Meter meter;
  std::array<Frame, 2> frames;
  std::size_t next = 0;
  bool lost = false;
};

Gpu::Gpu(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
Gpu::Gpu(Gpu&&) noexcept = default;
Gpu& Gpu::operator=(Gpu&&) noexcept = default;
Gpu::~Gpu() = default;

Result<Gpu> Gpu::open(const GpuOptions& options) {
  return attempt([&] { return Gpu(std::make_unique<Impl>(options)); });
}

const std::string& Gpu::name() const { return impl_->device.name; }

Result<Staged> Gpu::stage(std::span<const Image> levels) const {
  return attempt([&] {
    Staged out;
    out.data_ = impl_->staged(levels);
    return out;
  });
}

Result<Staged> Gpu::stage(const PackedImage& image) const {
  return attempt([&] {
    Staged out;
    out.data_ = std::make_shared<const Staged::Data>(impl_->device, std::as_bytes(std::span(image.bytes)),
                                                     halvesOf(image.extent), image.format);
    return out;
  });
}

Result<Staged> Gpu::stage(std::span<const std::byte> bytes) const {
  return attempt([&] {
    Staged out;
    out.data_ = std::make_shared<const Staged::Data>(impl_->device, bytes, std::vector<Extent>{});
    return out;
  });
}

Result<TextureId> Gpu::texture(const Staged& staged) {
  return attempt([&] { return impl_->addTexture(staged.data_); });
}

Result<BufferId> Gpu::buffer(const Staged& staged) {
  return attempt([&] { return impl_->addBuffer(staged.data_); });
}

Result<TextureId> Gpu::texture(std::span<const Image> levels) {
  const auto staged = stage(levels);
  return staged ? texture(*staged) : std::unexpected(staged.error());
}

Result<BufferId> Gpu::buffer(std::span<const std::byte> bytes) {
  const auto staged = stage(bytes);
  return staged ? buffer(*staged) : std::unexpected(staged.error());
}

bool Gpu::traces() const { return impl_->device.traces; }

Result<SolidId> Gpu::solid(const SolidSpec& spec) {
  return attempt([&] { return impl_->addSolid(spec); });
}

std::size_t Gpu::size(SolidId solid) const { return impl_->resources.solids.at(solid.index).memory.size; }

Result<std::vector<PipelineId>> Gpu::pipelines(std::span<const PipelineSpec> specs) {
  return attempt([&] {
    std::vector<PipelineId> out;
    for (const VkPipeline pipeline : makePipelines(impl_->device, specs)) {
      out.push_back(impl_->resources.pipelines.add(pipeline));
    }
    return out;
  });
}

Result<void> Gpu::release(TextureId texture) {
  return attempt([&] { impl_->removeTexture(texture); });
}

Result<void> Gpu::release(BufferId buffer) {
  return attempt([&] { impl_->removeBuffer(buffer); });
}

Result<void> Gpu::release(SolidId solid) {
  return attempt([&] { impl_->removeSolid(solid); });
}

Result<void> Gpu::draw(const Graph& graph, std::optional<GraphTexture> output, Image* capture) {
  return attempt([&] { impl_->watched([&] { impl_->draw(graph, output, capture); }); });
}

Result<void> Gpu::ready() {
  return attempt([&] { impl_->watched([&] { impl_->ready(); }); });
}

bool Gpu::lost() const { return impl_->lost; }

std::size_t Gpu::memory() const {
  const VkPhysicalDeviceMemoryProperties* about = nullptr;
  vmaGetMemoryProperties(impl_->device.allocator, &about);
  std::array<VmaBudget, VK_MAX_MEMORY_HEAPS> budgets{};
  vmaGetHeapBudgets(impl_->device.allocator, budgets.data());
  VkDeviceSize most = 0;
  for (std::uint32_t i = 0; i < about->memoryHeapCount; ++i) {
    if ((about->memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) != 0)
      most = std::max(most, budgets.at(i).budget);
  }
  return most;
}

std::vector<PassTime> Gpu::recentTimes() const { return impl_->stopwatch.average(); }

const Meter& Gpu::meter() const { return impl_->meter; }

void Gpu::sync(bool wanted) { impl_->swapchain.sync(wanted); }
double Gpu::lastFrame() const { return impl_->stopwatch.last(); }

Result<std::vector<PassTime>> Gpu::times() const {
  return attempt([&] {
    for (Frame& frame : impl_->frames) {
      frame.wait();
      frame.readTimes();
    }
    return impl_->stopwatch.average();
  });
}

}  // namespace adam
