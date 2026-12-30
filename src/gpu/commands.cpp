#include "gpu/commands.hpp"

#include <volk.h>
#include <vulkan/vulkan_core.h>

#include <cstddef>
#include <cstdint>
#include <span>

#include "gpu/device.hpp"
#include "gpu/frame.hpp"
#include "gpu/graph.hpp"
#include "gpu/types.hpp"
#include "gpu/vulkan.hpp"

namespace adam {

void Commands::area(Rect rect) {
  // Altura negativa: y para cima, como no resto da engine.
  const VkViewport viewport{.x = static_cast<float>(rect.x),
                            .y = static_cast<float>(rect.y + rect.height),
                            .width = static_cast<float>(rect.width),
                            .height = -static_cast<float>(rect.height),
                            .minDepth = 0,
                            .maxDepth = 1};
  vkCmdSetViewport(frame_.commands, 0, 1, &viewport);
  clip(rect);
}

void Commands::clip(Rect rect) {
  const VkRect2D scissor{{static_cast<std::int32_t>(rect.x), static_cast<std::int32_t>(rect.y)},
                         {rect.width, rect.height}};
  vkCmdSetScissor(frame_.commands, 0, 1, &scissor);
}

void Commands::wipe(Rect rect) {
  const VkClearAttachment depth{.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT, .clearValue = {}};
  const VkClearRect where{.rect = {{static_cast<std::int32_t>(rect.x), static_cast<std::int32_t>(rect.y)},
                                   {rect.width, rect.height}},
                          .baseArrayLayer = 0,
                          .layerCount = 1};
  vkCmdClearAttachments(frame_.commands, 1, &depth, 1, &where);
}

void Commands::use(PipelineId pipeline) {
  vkCmdBindPipeline(frame_.commands, VK_PIPELINE_BIND_POINT_GRAPHICS,
                    frame_.resources.pipelines.at(pipeline));
}

void Commands::push(std::span<const std::byte> bytes) {
  if (bytes.size() > Device::pushSize) throw VulkanError("parâmetros demais para o shader");
  vkCmdPushConstants(frame_.commands, frame_.device.layout, VK_SHADER_STAGE_ALL, 0,
                     static_cast<std::uint32_t>(bytes.size()), bytes.data());
}

void Commands::draw(std::uint32_t vertices, std::uint32_t instances) {
  vkCmdDraw(frame_.commands, vertices, instances, 0, 0);
}

void Commands::drawIndexed(BufferId indices, std::uint32_t first, std::uint32_t count,
                           std::uint32_t instances) {
  vkCmdBindIndexBuffer(frame_.commands, frame_.resources.buffers[indices.index].handle, 0,
                       VK_INDEX_TYPE_UINT32);
  vkCmdDrawIndexed(frame_.commands, count, instances, first, 0, 0);
}

std::uint64_t Commands::upload(std::span<const std::byte> bytes) { return frame_.upload(bytes); }

std::uint64_t Commands::share(std::span<const std::byte> bytes) { return frame_.share(bytes); }

std::uint64_t Commands::address(BufferId buffer) const {
  return frame_.resources.buffers[buffer.index].address;
}

std::uint64_t Commands::memory(GraphBuffer buffer) const { return frame_.memories.at(buffer.index).address; }

std::uint64_t Commands::raised() const { return frame_.raised.address(); }

TextureId Commands::texture(GraphTexture texture) const {
  return {frame_.images[texture.index]->texture.slot};
}

}  // namespace adam
