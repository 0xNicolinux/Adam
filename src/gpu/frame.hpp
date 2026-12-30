#pragma once
#include <vulkan/vulkan_core.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "base/image.hpp"
#include "gpu/barriers.hpp"
#include "gpu/device.hpp"
#include "gpu/graph.hpp"
#include "gpu/solids.hpp"
#include "gpu/types.hpp"

namespace adam {

// Os pipelines, que outras threads também criam enquanto um quadro é gravado.
class PipelineShelf {
 public:
  PipelineId add(VkPipeline pipeline) {
    const std::scoped_lock lock(mutex_);
    all_.push_back(pipeline);
    return {static_cast<std::uint32_t>(all_.size() - 1)};
  }
  [[nodiscard]] VkPipeline at(PipelineId id) const {
    const std::scoped_lock lock(mutex_);
    return all_[id.index];
  }
  // Só com as outras threads paradas.
  [[nodiscard]] std::span<const VkPipeline> all() const { return all_; }

 private:
  mutable std::mutex mutex_;
  std::vector<VkPipeline> all_;
};

// O que vive de um quadro para o outro. O índice é o número dos Ids, menos nas texturas, que usam slot.
struct Resources {
  std::vector<Texture> textures;
  std::vector<Buffer> buffers;
  PipelineShelf pipelines;
  std::vector<RaySolid> solids;
};

// As imagens dos grafos, reaproveitadas de um quadro para o outro.
class ImagePool {
 public:
  struct Entry {
    std::string name;
    Texture texture;
    ImageUse use;
    bool wanted = false;
    int idle = 0;  // há quantos quadros ninguém a pede
  };

  explicit ImagePool(Device& device) : device_(device) {}
  ImagePool(const ImagePool&) = delete;
  ImagePool& operator=(const ImagePool&) = delete;
  ~ImagePool();

  // Uma entrada por imagem do grafo, na mesma ordem. As que sobram de outro tamanho vão para leaving na
  // hora; as outras esperam um pouco, porque a interface costuma pedi-las de novo. Quem chama as apaga quando
  // a placa parar de usá-las: esperar por ela aqui travaria o jogo a cada troca de escala.
  std::vector<Entry*> prepare(const Graph& graph, std::vector<Texture>& leaving);

 private:
  Device& device_;
  std::vector<std::unique_ptr<Entry>> entries_;
};

// A memória que os grafos preenchem na placa. Uma por nome, e só cresce.
class MemoryPool {
 public:
  explicit MemoryPool(Device& device) : device_(device) {}
  MemoryPool(const MemoryPool&) = delete;
  MemoryPool& operator=(const MemoryPool&) = delete;
  ~MemoryPool();

  // As que ficaram pequenas vão para leaving.
  std::vector<Buffer> prepare(const Graph& graph, std::vector<Buffer>& leaving);

 private:
  Device& device_;
  std::map<std::string, Buffer> known_;
};

// A soma dos tempos de cada passada, na ordem em que apareceram.
class Stopwatch {
 public:
  void add(const std::string& name, double milliseconds);
  void endFrame();
  [[nodiscard]] double last() const { return last_; }
  [[nodiscard]] std::vector<PassTime> average() const;

 private:
  static constexpr std::uint32_t opening = 16;
  std::vector<PassTime> sums_;
  std::vector<double> nows_;  // deste quadro, um para cada em sums_
  double now_ = 0, last_ = 0;
  std::uint32_t frames_ = 0;
  bool opened_ = false;
};

// Tudo o que um quadro usa enquanto a placa trabalha nele. Há dois, para a CPU adiantar o seguinte.
class Frame {
 public:
  // Com stopwatch, mede cada passada.
  Frame(Device& device, const Resources& resources, Stopwatch* stopwatch);
  Frame(const Frame&) = delete;
  Frame& operator=(const Frame&) = delete;
  ~Frame();

  // Espera a placa terminar o uso anterior deste quadro e recomeça.
  void begin();
  void run(const Graph& graph, std::vector<ImagePool::Entry*> images, std::vector<Buffer> memories);
  void wait() const;
  // Soma ao cronômetro os tempos do último quadro. Só depois de wait().
  void readTimes();

  [[nodiscard]] std::uint64_t upload(std::span<const std::byte> bytes);
  // O que já foi enviado neste quadro não vai de novo.
  [[nodiscard]] std::uint64_t share(std::span<const std::byte> bytes);

  Device& device;
  const Resources& resources;
  VkCommandBuffer commands = VK_NULL_HANDLE;
  VkFence done = VK_NULL_HANDLE;
  VkSemaphore acquired = VK_NULL_HANDLE;
  std::vector<ImagePool::Entry*> images;
  std::vector<Buffer> memories;
  RaisedScene raised;
  std::vector<std::shared_ptr<const void>> kept;  // vive até a placa terminar este quadro
  struct Fetched {
    Buffer buffer;
    Extent extent;
    std::function<void(Image)> give;
  };
  std::vector<Fetched> fetched;  // o que a placa copia neste quadro e alguém espera

 private:
  void runPass(const Pass& pass);
  void drawPass(const Pass& pass);
  void prepareMemory(const Pass& pass) const;
  void stamp();

  VkCommandPool pool_ = VK_NULL_HANDLE;
  std::vector<Buffer> chunks_;  // memória para upload(); o último é o que está em uso
  VkDeviceSize used_ = 0;
  std::map<std::pair<const std::byte*, std::size_t>, std::uint64_t> shared_;  // o que share() já enviou
  Stopwatch* stopwatch_;
  VkQueryPool clock_ = VK_NULL_HANDLE;
  std::vector<std::string> timed_;  // as passadas medidas neste quadro
  std::uint32_t stamps_ = 0;
};

}  // namespace adam
