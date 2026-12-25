#pragma once
#include <vulkan/vulkan_core.h>

#include <vector>

namespace adam {

// Como uma imagem está sendo usada. A diferença entre dois usos diz o que a placa precisa esperar.
struct ImageUse {
  VkPipelineStageFlags2 stage = VK_PIPELINE_STAGE_2_NONE;
  VkAccessFlags2 access = VK_ACCESS_2_NONE;
  VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
  bool writes = false;
};

namespace uses {
constexpr ImageUse sampled{
    .stage = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
    .access = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
    .layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
constexpr ImageUse colorTarget{
    .stage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
    .access = VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
    .layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
    .writes = true};
constexpr ImageUse depthTarget{
    .stage = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
    .access = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
    .layout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
    .writes = true};
constexpr ImageUse copySource{.stage = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
                              .access = VK_ACCESS_2_TRANSFER_READ_BIT,
                              .layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL};
constexpr ImageUse copyTarget{.stage = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
                              .access = VK_ACCESS_2_TRANSFER_WRITE_BIT,
                              .layout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                              .writes = true};
constexpr ImageUse shown{.layout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR};
// Recém-entregue pela janela: o sinal dela é esperado na etapa de cópia.
constexpr ImageUse acquired{.stage = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT};
}  // namespace uses

// As esperas de uma passada, enviadas juntas.
class Barriers {
 public:
  // Passa a imagem de um uso para outro e guarda o novo em state. Duas leituras iguais não esperam.
  void change(VkImage image, VkImageAspectFlags aspect, ImageUse& state, const ImageUse& next);
  void flush(VkCommandBuffer commands);

 private:
  std::vector<VkImageMemoryBarrier2> list_;
};

}  // namespace adam
