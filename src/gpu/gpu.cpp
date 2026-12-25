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
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "base/error.hpp"
#include "base/image.hpp"
#include "gpu/barriers.hpp"
#include "gpu/device.hpp"
#include "gpu/frame.hpp"
#include "gpu/graph.hpp"
#include "gpu/pipeline.hpp"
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

VkOffset3D corner(Extent extent) {
  return {static_cast<std::int32_t>(extent.width), static_cast<std::int32_t>(extent.height), 1};
}

}  // namespace

struct Gpu::Impl {
  explicit Impl(const GpuOptions& options)
      : window(options.window),
        device(options.window, options.validate),
        pool(device),
        swapchain(device),
        frames{{{device, resources}, {device, resources}}} {
    const Image white{.extent = {1, 1}, .rgba = {255, 255, 255, 255}};
    (void)addTexture({&white, 1});
  }
  Impl(const Impl&) = delete;
  Impl& operator=(const Impl&) = delete;

  ~Impl() {
    vkDeviceWaitIdle(device.handle);
    for (const VkPipeline pipeline : resources.pipelines) vkDestroyPipeline(device.handle, pipeline, nullptr);
    for (const Buffer& buffer : resources.buffers) device.destroy(buffer);
    for (const Texture& texture : resources.textures) device.destroy(texture);
  }

  // Sobe bytes por um buffer temporário e deixa quem chamou gravar a cópia.
  void send(std::span<const std::byte> bytes,
            const std::function<void(VkCommandBuffer, const Buffer&)>& copy) const {
    const Buffer staging = device.createBuffer(bytes.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true);
    std::ranges::copy(bytes, staging.mapped);
    device.runNow([&](VkCommandBuffer commands) { copy(commands, staging); });
    device.destroy(staging);
  }

  TextureId addTexture(std::span<const Image> levels) {
    const Texture texture =
        device.createTexture(levels.front().extent, Format::color, VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                             static_cast<std::uint32_t>(levels.size()));
    resources.textures.push_back(texture);
    std::vector<std::uint8_t> bytes;
    std::vector<VkBufferImageCopy> regions;
    for (const Image& image : levels) {
      regions.push_back({.bufferOffset = bytes.size(),
                         .imageSubresource = wholeImage(static_cast<std::uint32_t>(regions.size())),
                         .imageExtent = {image.extent.width, image.extent.height, 1}});
      bytes.insert(bytes.end(), image.rgba.begin(), image.rgba.end());
    }
    send(std::as_bytes(std::span(bytes)), [&](VkCommandBuffer commands, const Buffer& staging) {
      ImageUse use;
      Barriers barriers;
      barriers.change(texture.handle, VK_IMAGE_ASPECT_COLOR_BIT, use, uses::copyTarget);
      barriers.flush(commands);
      vkCmdCopyBufferToImage(commands, staging.handle, texture.handle, use.layout,
                             static_cast<std::uint32_t>(regions.size()), regions.data());
      barriers.change(texture.handle, VK_IMAGE_ASPECT_COLOR_BIT, use, uses::sampled);
      barriers.flush(commands);
    });
    return {texture.slot};
  }

  BufferId addBuffer(std::span<const std::byte> bytes) {
    const Buffer buffer = device.createBuffer(
        bytes.size(),
        flags(VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
              VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT),
        false);
    resources.buffers.push_back(buffer);
    send(bytes, [&](VkCommandBuffer commands, const Buffer& staging) {
      const VkBufferCopy region{.size = bytes.size()};
      vkCmdCopyBuffer(commands, staging.handle, buffer.handle, 1, &region);
    });
    return {static_cast<std::uint32_t>(resources.buffers.size() - 1)};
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

  void draw(const Graph& graph, std::optional<GraphTexture> output, Image* capture) {
    Frame& frame = frames.at(next);
    next = (next + 1) % frames.size();
    frame.begin();
    const std::vector<ImagePool::Entry*> images = pool.prepare(graph);
    frame.run(graph, images);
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
  ImagePool pool;
  Swapchain swapchain;
  std::array<Frame, 2> frames;
  std::size_t next = 0;
};

Gpu::Gpu(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
Gpu::Gpu(Gpu&&) noexcept = default;
Gpu& Gpu::operator=(Gpu&&) noexcept = default;
Gpu::~Gpu() = default;

Result<Gpu> Gpu::open(const GpuOptions& options) {
  return attempt([&] { return Gpu(std::make_unique<Impl>(options)); });
}

const std::string& Gpu::name() const { return impl_->device.name; }

Result<TextureId> Gpu::texture(std::span<const Image> levels) {
  return attempt([&] { return impl_->addTexture(levels); });
}

Result<BufferId> Gpu::buffer(std::span<const std::byte> bytes) {
  return attempt([&] { return impl_->addBuffer(bytes); });
}

Result<PipelineId> Gpu::pipeline(const PipelineSpec& spec) {
  return attempt([&] {
    impl_->resources.pipelines.push_back(makePipeline(impl_->device, spec));
    return PipelineId{static_cast<std::uint32_t>(impl_->resources.pipelines.size() - 1)};
  });
}

Result<void> Gpu::draw(const Graph& graph, std::optional<GraphTexture> output, Image* capture) {
  return attempt([&] { impl_->draw(graph, output, capture); });
}

}  // namespace adam
