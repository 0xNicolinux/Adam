#pragma once
#include <vulkan/vulkan_core.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "gpu/barriers.hpp"
#include "gpu/device.hpp"
#include "gpu/graph.hpp"

namespace adam {

// O que foi criado uma vez e vive até o fim: o índice é o número dos Ids.
struct Resources {
  std::vector<Texture> textures;
  std::vector<Buffer> buffers;
  std::vector<VkPipeline> pipelines;
};

// As imagens dos grafos, reaproveitadas de um quadro para o outro.
class ImagePool {
 public:
  struct Entry {
    std::string name;
    Texture texture;
    ImageUse use;
    bool wanted = false;
  };

  explicit ImagePool(Device& device) : device_(device) {}
  ImagePool(const ImagePool&) = delete;
  ImagePool& operator=(const ImagePool&) = delete;
  ~ImagePool();

  // Uma entrada por imagem do grafo, na mesma ordem. As que sobraram do tamanho antigo são apagadas.
  std::vector<Entry*> prepare(const Graph& graph);

 private:
  Device& device_;
  std::vector<std::unique_ptr<Entry>> entries_;
};

// Tudo o que um quadro usa enquanto a placa trabalha nele. Há dois, para a CPU adiantar o seguinte.
class Frame {
 public:
  Frame(Device& device, const Resources& resources);
  Frame(const Frame&) = delete;
  Frame& operator=(const Frame&) = delete;
  ~Frame();

  // Espera a placa terminar o uso anterior deste quadro e recomeça.
  void begin();
  void run(const Graph& graph, std::vector<ImagePool::Entry*> images);
  void wait() const;

  [[nodiscard]] std::uint64_t upload(std::span<const std::byte> bytes);

  Device& device;
  const Resources& resources;
  VkCommandBuffer commands = VK_NULL_HANDLE;
  VkFence done = VK_NULL_HANDLE;
  VkSemaphore acquired = VK_NULL_HANDLE;
  std::vector<ImagePool::Entry*> images;

 private:
  void runPass(const Pass& pass);

  VkCommandPool pool_ = VK_NULL_HANDLE;
  std::vector<Buffer> chunks_;  // memória para upload(); o último é o que está em uso
  VkDeviceSize used_ = 0;
};

}  // namespace adam
