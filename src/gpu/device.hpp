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
struct PhysicalDevice;
}  // namespace vkb

namespace adam {

struct Buffer {
  VkBuffer handle = VK_NULL_HANDLE;
  VmaAllocation memory = VK_NULL_HANDLE;
  VkDeviceSize size = 0;
  std::byte* mapped = nullptr;  // vazio se a CPU não a enxerga
  VkDeviceAddress address = 0;
};

// A árvore de triângulos que os raios percorrem.
struct RaySolid {
  VkAccelerationStructureKHR handle = VK_NULL_HANDLE;
  Buffer memory;
  VkDeviceAddress address = 0;
};

struct Texture {
  VkImage handle = VK_NULL_HANDLE;
  VmaAllocation memory = VK_NULL_HANDLE;
  VkImageView view = VK_NULL_HANDLE;
  Extent extent;
  Format format = Format::color;
  std::uint32_t slot = 0;  // lugar na lista que os shaders enxergam
  bool fine = false;       // com várias amostras por ponto; não entra na lista
};

[[nodiscard]] VkFormat vulkanFormat(Format format);
[[nodiscard]] VkImageAspectFlags aspectOf(Format format);

// A instância, a placa, a fila e a memória. Quem cria algo aqui o devolve com destroy().
class Device {
 public:
  static constexpr std::uint32_t maxTextures = 4096;
  static constexpr std::uint32_t pushSize = 128;

  // rays: usa os raios da placa, se ela os tem.
  Device(const Window* window, bool validate, bool rays);
  Device(const Device&) = delete;
  Device& operator=(const Device&) = delete;
  ~Device();

  [[nodiscard]] Buffer createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, bool mapped) const;
  [[nodiscard]] Texture createTexture(Extent extent, Format format, VkImageUsageFlags usage,
                                      std::uint32_t levels = 1, bool fine = false);
  // O uso a mais dos buffers de que uma árvore pode sair.
  [[nodiscard]] VkBufferUsageFlags treeInput() const {
    return traces ? VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR : 0;
  }
  void destroy(const Buffer& buffer) const;
  void destroy(const Texture& texture);
  void destroy(const RaySolid& solid) const;

  // Grava e espera terminar. Serve ao carregamento, não ao quadro.
  void runNow(const std::function<void(VkCommandBuffer)>& record) const;
  // Lança o primeiro aviso da validação, se houve algum.
  void checkMessages() const;
  // O que o driver sabe de uma queda da placa, para quem for consertar.
  [[nodiscard]] std::string fault() const;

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
  bool traces = false;           // segue raios
  VkDeviceSize scratchStep = 1;  // onde o rascunho da montagem de uma árvore pode começar

 private:
  vkb::Instance openInstance(const Window* window, bool validate);
  void openDevice(const vkb::Instance& instanceInfo, bool rays);
  // Pede os raios à placa escolhida. Falso se ela não os tem.
  static bool askRays(vkb::PhysicalDevice& chosen);
  static bool askFault(vkb::PhysicalDevice& chosen);
  void openTable();
  void close() noexcept;

  bool tells_ = false;  // o driver explica uma queda
  VkDebugUtilsMessengerEXT messenger_ = VK_NULL_HANDLE;
  VkDescriptorPool pool_ = VK_NULL_HANDLE;
  VkCommandPool commands_ = VK_NULL_HANDLE;
  std::vector<VkSampler> samplers_;
  std::vector<std::uint32_t> freeSlots_;
  std::unique_ptr<std::string> firstMessage_ = std::make_unique<std::string>();
};

}  // namespace adam
