#pragma once
#include <vulkan/vulkan_core.h>

#include "gpu/device.hpp"
#include "gpu/types.hpp"

namespace adam {

[[nodiscard]] VkPipeline makePipeline(const Device& device, const PipelineSpec& spec);

}  // namespace adam
