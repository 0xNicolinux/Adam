#include "gpu/pipeline.hpp"

#include <volk.h>
#include <vulkan/vulkan_core.h>

#include <array>
#include <cstdint>
#include <vector>

#include "gpu/device.hpp"
#include "gpu/types.hpp"
#include "gpu/vulkan.hpp"

namespace adam {

namespace {

VkPipelineColorBlendAttachmentState blending(bool mix, bool paints) {
  if (!paints) return {};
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

}  // namespace

VkPipeline makePipeline(const Device& device, const PipelineSpec& spec) {
  // Só existe durante a criação.
  const VkShaderModuleCreateInfo moduleInfo{.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
                                            .codeSize = spec.code.size_bytes(),
                                            .pCode = spec.code.data()};
  VkShaderModule module = VK_NULL_HANDLE;
  check(vkCreateShaderModule(device.handle, &moduleInfo, nullptr, &module), "shader recusado");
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
      .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT};
  const VkPipelineDepthStencilStateCreateInfo depth{
      .sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
      .depthTestEnable = spec.depth ? VK_TRUE : VK_FALSE,
      .depthWriteEnable = spec.depth && !spec.blend ? VK_TRUE : VK_FALSE,
      .depthCompareOp = VK_COMPARE_OP_GREATER_OR_EQUAL};
  std::vector<VkPipelineColorBlendAttachmentState> paint;
  std::vector<VkFormat> formats;
  for (const Format format : spec.colors) {
    paint.push_back(blending(spec.blend, paint.size() < spec.paints));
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
                                          .stageCount = stages.size(),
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
  VkPipeline pipeline = VK_NULL_HANDLE;
  const VkResult result =
      vkCreateGraphicsPipelines(device.handle, VK_NULL_HANDLE, 1, &info, nullptr, &pipeline);
  vkDestroyShaderModule(device.handle, module, nullptr);
  check(result, "shader recusado");
  return pipeline;
}

}  // namespace adam
