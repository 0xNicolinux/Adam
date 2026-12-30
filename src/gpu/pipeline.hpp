#pragma once
#include <vulkan/vulkan_core.h>

#include <span>
#include <vector>

#include "gpu/device.hpp"
#include "gpu/types.hpp"

namespace adam {

[[nodiscard]] std::vector<VkPipeline> makePipelines(const Device& device,
                                                    std::span<const PipelineSpec> specs);

}  // namespace adam
