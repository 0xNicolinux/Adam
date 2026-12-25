#include "gpu/barriers.hpp"

#include <volk.h>
#include <vulkan/vulkan_core.h>

#include <cstdint>

namespace adam {

void Barriers::change(VkImage image, VkImageAspectFlags aspect, ImageUse& state, const ImageUse& next) {
  if (!state.writes && !next.writes && state.layout == next.layout) return;
  list_.push_back({.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
                   .srcStageMask = state.stage,
                   .srcAccessMask = state.writes ? state.access : VK_ACCESS_2_NONE,
                   .dstStageMask = next.stage,
                   .dstAccessMask = next.access,
                   .oldLayout = state.layout,
                   .newLayout = next.layout,
                   .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                   .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                   .image = image,
                   .subresourceRange = {aspect, 0, VK_REMAINING_MIP_LEVELS, 0, 1}});
  state = next;
}

void Barriers::flush(VkCommandBuffer commands) {
  if (list_.empty()) return;
  const VkDependencyInfo info{.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
                              .imageMemoryBarrierCount = static_cast<std::uint32_t>(list_.size()),
                              .pImageMemoryBarriers = list_.data()};
  vkCmdPipelineBarrier2(commands, &info);
  list_.clear();
}

}  // namespace adam
