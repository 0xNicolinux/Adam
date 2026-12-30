#pragma once
#include <vulkan/vulkan_core.h>

#include <cstdint>
#include <vector>

#include "base/image.hpp"
#include "gpu/device.hpp"

namespace adam {

// As imagens que a janela mostra, em rodízio.
class Swapchain {
 public:
  explicit Swapchain(Device& device) : device_(device) {}
  Swapchain(const Swapchain&) = delete;
  Swapchain& operator=(const Swapchain&) = delete;
  ~Swapchain() { drop(); }

  // Pega a próxima imagem e a refaz se a janela mudou de tamanho. Falso se não há onde mostrar.
  [[nodiscard]] bool acquire(VkSemaphore ready, Extent size);
  void present();
  void sync(bool wanted) {
    if (wanted != synced_) asked_ = {};
    synced_ = wanted;
  }

  [[nodiscard]] VkImage image() const { return images_[current_]; }
  // Avisa que a imagem atual ficou pronta.
  [[nodiscard]] VkSemaphore finished() const { return finished_[current_]; }
  [[nodiscard]] Extent extent() const { return extent_; }
  [[nodiscard]] VkFormat format() const { return format_; }
  [[nodiscard]] bool readable() const { return readable_; }

 private:
  void build(Extent size);
  void drop();

  Device& device_;
  VkSwapchainKHR handle_ = VK_NULL_HANDLE;
  VkFormat format_ = VK_FORMAT_UNDEFINED;
  Extent extent_;
  Extent asked_;
  bool readable_ = false, synced_ = true;
  std::vector<VkImage> images_;
  std::vector<VkSemaphore> finished_;
  std::uint32_t current_ = 0;
};

}  // namespace adam
