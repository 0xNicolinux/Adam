#pragma once
#include <vk_mem_alloc.h>
#include <vulkan/vulkan_core.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "base/image.hpp"
#include "gpu/types.hpp"
#include "plataforma/window.hpp"

namespace vkb {
struct Instance;
}

namespace adam {

struct Buffer {
  VkBuffer handle = VK_NULL_HANDLE;
  VmaAllocation memory = VK_NULL_HANDLE;
  VkDeviceSize size = 0;
  std::byte* mapped = nullptr;  // vazio se a CPU não a enxerga
  VkDeviceAddress address = 0;
};

struct Texture {
  VkImage handle = VK_NULL_HANDLE;
  VmaAllocation memory = VK_NULL_HANDLE;
  VkImageView view = VK_NULL_HANDLE;
  Extent extent;
  Format format = Format::color;
  std::uint32_t slot = 0;  // lugar na lista que os shaders enxergam
};

[[nodiscard]] VkFormat vulkanFormat(Format format);
[[nodiscard]] VkImageAspectFlags aspectOf(Format format);

// A instância, a placa, a fila e a memória. Quem cria algo aqui o devolve com destroy().
class Device {
 public:
  static constexpr std::uint32_t maxTextures = 4096;
  static constexpr std::uint32_t pushSize = 128;

  Device(const Window* window, bool validate);
  Device(const Device&) = delete;
  Device& operator=(const Device&) = delete;
  ~Device();

  [[nodiscard]] Buffer createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, bool mapped) const;
  [[nodiscard]] Texture createTexture(Extent extent, Format format, VkImageUsageFlags usage,
                                      std::uint32_t levels = 1);
  void destroy(const Buffer& buffer) const;
  void destroy(const Texture& texture);

  // Grava e espera terminar. Serve ao carregamento, não ao quadro.
  void runNow(const std::function<void(VkCommandBuffer)>& record) const;
  // Lança o primeiro aviso da validação, se houve algum.
  void checkMessages() const;

  VkInstance instance = VK_NULL_HANDLE;
  VkSurfaceKHR surface = VK_NULL_HANDLE;
  VkPhysicalDevice physical = VK_NULL_HANDLE;
  VkDevice handle = VK_NULL_HANDLE;
  VkQueue queue = VK_NULL_HANDLE;
  std::uint32_t family = 0;
  VmaAllocator allocator = VK_NULL_HANDLE;
  // A lista de texturas e os quatro parâmetros de todo shader.
  VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
  VkPipelineLayout layout = VK_NULL_HANDLE;
  VkDescriptorSet set = VK_NULL_HANDLE;
  std::string name;
  bool debug = false;

 private:
  vkb::Instance openInstance(const Window* window, bool validate);
  void openDevice(const vkb::Instance& instanceInfo);
  void openTable();
  void close() noexcept;

  VkDebugUtilsMessengerEXT messenger_ = VK_NULL_HANDLE;
  VkDescriptorPool pool_ = VK_NULL_HANDLE;
  VkCommandPool commands_ = VK_NULL_HANDLE;
  std::vector<VkSampler> samplers_;
  std::vector<std::uint32_t> freeSlots_;
  std::unique_ptr<std::string> firstMessage_ = std::make_unique<std::string>();
};

}  // namespace adam
