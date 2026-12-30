#include "gpu/swapchain.hpp"

#include <VkBootstrap.h>
#include <volk.h>
#include <vulkan/vulkan_core.h>

#include <cstdint>

#include "base/image.hpp"
#include "gpu/vulkan.hpp"

namespace adam {

void Swapchain::build(Extent size) {
  drop();
  VkSurfaceCapabilitiesKHR abilities;
  check(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(device_.physical, device_.surface, &abilities),
        "a janela sumiu");
  readable_ = (abilities.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) != 0;
  vkb::SwapchainBuilder builder(device_.physical, device_.handle, device_.surface, device_.family,
                                device_.family);
  // Sem conversão de cor pelo caminho: a imagem que calculamos já está na curva da tela.
  builder.set_desired_format({VK_FORMAT_B8G8R8A8_UNORM, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR})
      .add_fallback_format({VK_FORMAT_R8G8B8A8_UNORM, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR})
      .set_desired_present_mode(synced_ ? VK_PRESENT_MODE_FIFO_KHR : VK_PRESENT_MODE_IMMEDIATE_KHR)
      .add_fallback_present_mode(synced_ ? VK_PRESENT_MODE_FIFO_KHR : VK_PRESENT_MODE_MAILBOX_KHR)
      .add_fallback_present_mode(VK_PRESENT_MODE_FIFO_KHR)
      .set_desired_extent(size.width, size.height)
      .set_image_usage_flags(VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                             (readable_ ? VK_IMAGE_USAGE_TRANSFER_SRC_BIT : 0U));
  auto built = builder.build();
  if (!built) throw VulkanError("não consegui preparar a janela: " + built.error().message());
  handle_ = built->swapchain;
  format_ = built->image_format;
  extent_ = {.width = built->extent.width, .height = built->extent.height};
  asked_ = size;
  std::uint32_t count = 0;
  check(vkGetSwapchainImagesKHR(device_.handle, handle_, &count, nullptr), "não consegui preparar a janela");
  images_.resize(count);
  check(vkGetSwapchainImagesKHR(device_.handle, handle_, &count, images_.data()),
        "não consegui preparar a janela");
  const VkSemaphoreCreateInfo info{.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
  finished_.resize(count);
  for (VkSemaphore& semaphore : finished_) {
    check(vkCreateSemaphore(device_.handle, &info, nullptr, &semaphore), "não consegui preparar a janela");
  }
}

void Swapchain::drop() {
  if (handle_ == VK_NULL_HANDLE) return;
  vkDeviceWaitIdle(device_.handle);
  for (const VkSemaphore semaphore : finished_) vkDestroySemaphore(device_.handle, semaphore, nullptr);
  vkDestroySwapchainKHR(device_.handle, handle_, nullptr);
  finished_.clear();
  images_.clear();
  handle_ = VK_NULL_HANDLE;
}

bool Swapchain::acquire(VkSemaphore ready, Extent size) {
  if (size.width == 0 || size.height == 0) return false;
  if (handle_ == VK_NULL_HANDLE || size != asked_) build(size);
  for (int attempt = 0; attempt < 3; ++attempt) {
    const VkResult result =
        vkAcquireNextImageKHR(device_.handle, handle_, UINT64_MAX, ready, VK_NULL_HANDLE, &current_);
    if (result == VK_SUCCESS || result == VK_SUBOPTIMAL_KHR) return true;
    if (result != VK_ERROR_OUT_OF_DATE_KHR) check(result, "a janela não entregou uma imagem");
    build(size);
  }
  return false;
}

void Swapchain::present() {
  const VkSemaphore semaphore = finished();
  const VkPresentInfoKHR info{.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
                              .waitSemaphoreCount = 1,
                              .pWaitSemaphores = &semaphore,
                              .swapchainCount = 1,
                              .pSwapchains = &handle_,
                              .pImageIndices = &current_};
  const VkResult result = vkQueuePresentKHR(device_.queue, &info);
  // Tamanho mudou enquanto desenhava: refaz na próxima vez.
  if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR) {
    asked_ = {};
  } else {
    check(result, "a janela não aceitou a imagem");
  }
}

}  // namespace adam
