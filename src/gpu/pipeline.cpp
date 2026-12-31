#include "gpu/pipeline.hpp"

#include <volk.h>
#include <vulkan/vulkan_core.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <numeric>
#include <span>
#include <thread>
#include <vector>

#include "gpu/device.hpp"
#include "gpu/types.hpp"
#include "gpu/vulkan.hpp"

namespace adam {

namespace {

VkPipelineColorBlendAttachmentState blending(bool mix) {
  return {.blendEnable = mix ? VK_TRUE : VK_FALSE,
          .srcColorBlendFactor = VK_BLEND_FACTOR_ONE,  // a cor já vem multiplicada pelo alfa
          .dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
          .colorBlendOp = VK_BLEND_OP_ADD,
          .srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE,
          .dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
          .alphaBlendOp = VK_BLEND_OP_ADD,
          .colorWriteMask = flags(VK_COLOR_COMPONENT_R_BIT, VK_COLOR_COMPONENT_G_BIT,
                                  VK_COLOR_COMPONENT_B_BIT, VK_COLOR_COMPONENT_A_BIT)};
}

// Com falha, pipeline fica vazio.
VkResult makePipeline(const Device& device, const PipelineSpec& spec, VkPipeline& pipeline) {
  // Só existe durante a criação.
  const VkShaderModuleCreateInfo moduleInfo{.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
                                            .codeSize = spec.code.size_bytes(),
                                            .pCode = spec.code.data()};
  VkShaderModule module = VK_NULL_HANDLE;
  const VkResult read = vkCreateShaderModule(device.handle, &moduleInfo, nullptr, &module);
  if (read != VK_SUCCESS) return read;
  const std::array<VkPipelineShaderStageCreateInfo, 2> stages = {
      {{.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
        .stage = VK_SHADER_STAGE_VERTEX_BIT,
        .module = module,
        .pName = spec.vertex},
       {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
        .stage = VK_SHADER_STAGE_FRAGMENT_BIT,
        .module = module,
        .pName = spec.fragment}}};
  // Os vértices são lidos pelo shader, a partir do endereço que ele recebe.
  const VkPipelineVertexInputStateCreateInfo input{
      .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
  const VkPipelineInputAssemblyStateCreateInfo assembly{
      .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
      .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
  const VkPipelineViewportStateCreateInfo viewport{
      .sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, .viewportCount = 1, .scissorCount = 1};
  // Os dois lados aparecem: um sprite é visto por trás.
  const VkPipelineRasterizationStateCreateInfo raster{
      .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
      .polygonMode = VK_POLYGON_MODE_FILL,
      .cullMode = VK_CULL_MODE_NONE,
      .frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE,
      .lineWidth = 1};
  const VkPipelineMultisampleStateCreateInfo samples{
      .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
      .rasterizationSamples = spec.fine ? VK_SAMPLE_COUNT_4_BIT : VK_SAMPLE_COUNT_1_BIT};
  const VkPipelineDepthStencilStateCreateInfo depth{
      .sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
      .depthTestEnable = spec.depth ? VK_TRUE : VK_FALSE,
      .depthWriteEnable = spec.depth && !spec.blend && !spec.match ? VK_TRUE : VK_FALSE,
      .depthCompareOp = spec.match ? VK_COMPARE_OP_EQUAL : VK_COMPARE_OP_GREATER_OR_EQUAL};
  std::vector<VkPipelineColorBlendAttachmentState> paint;
  std::vector<VkFormat> formats;
  for (const Format format : spec.colors) {
    paint.push_back(blending(spec.blend));
    formats.push_back(vulkanFormat(format));
  }
  const VkPipelineColorBlendStateCreateInfo blend{
      .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
      .attachmentCount = static_cast<std::uint32_t>(paint.size()),
      .pAttachments = paint.data()};
  const std::array<VkDynamicState, 2> changing = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
  const VkPipelineDynamicStateCreateInfo dynamic{
      .sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
      .dynamicStateCount = changing.size(),
      .pDynamicStates = changing.data()};
  const VkPipelineRenderingCreateInfo rendering{
      .sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
      .colorAttachmentCount = blend.attachmentCount,
      .pColorAttachmentFormats = formats.data(),
      .depthAttachmentFormat = spec.depth ? vulkanFormat(*spec.depth) : VK_FORMAT_UNDEFINED};
  const VkGraphicsPipelineCreateInfo info{.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
                                          .pNext = &rendering,
                                          .stageCount = spec.fragment != nullptr ? 2U : 1U,
                                          .pStages = stages.data(),
                                          .pVertexInputState = &input,
                                          .pInputAssemblyState = &assembly,
                                          .pViewportState = &viewport,
                                          .pRasterizationState = &raster,
                                          .pMultisampleState = &samples,
                                          .pDepthStencilState = &depth,
                                          .pColorBlendState = &blend,
                                          .pDynamicState = &dynamic,
                                          .layout = device.layout};
  const VkResult result =
      vkCreateGraphicsPipelines(device.handle, VK_NULL_HANDLE, 1, &info, nullptr, &pipeline);
  vkDestroyShaderModule(device.handle, module, nullptr);
  return result;
}

}  // namespace

std::vector<VkPipeline> makePipelines(const Device& device, std::span<const PipelineSpec> specs) {
  std::vector<VkPipeline> out(specs.size(), VK_NULL_HANDLE);
  std::vector<VkResult> results(specs.size(), VK_SUCCESS);
  // Os shaders maiores vão na frente: um deles começado por último atrasaria tudo.
  std::vector<std::size_t> order(specs.size());
  std::ranges::iota(order, std::size_t{0});
  std::ranges::stable_sort(order, std::greater{}, [&](std::size_t i) { return specs[i].code.size(); });
  std::atomic<std::size_t> next = 0;
  const auto work = [&] {
    for (std::size_t at = next++; at < order.size(); at = next++) {
      const std::size_t i = order[at];
      results[i] = makePipeline(device, specs[i], out[i]);
    }
  };
  {
    const std::size_t helpers =
        std::min<std::size_t>(specs.size(), std::max(std::thread::hardware_concurrency(), 1U));
    std::vector<std::jthread> threads;
    for (std::size_t i = 1; i < helpers; ++i) threads.emplace_back(work);
    work();
  }
  const auto failed = std::ranges::find_if(results, [](VkResult result) { return result != VK_SUCCESS; });
  if (failed != results.end()) {
    for (const VkPipeline pipeline : out) vkDestroyPipeline(device.handle, pipeline, nullptr);
    check(*failed, "shader recusado");
  }
  return out;
}

}  // namespace adam
