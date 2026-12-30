#pragma once
#include <vulkan/vulkan_core.h>

#include <cstdint>
#include <span>
#include <vector>

#include "gpu/device.hpp"
#include "gpu/graph.hpp"
#include "gpu/types.hpp"

namespace adam {

// Os triângulos de uma malha: de onde a placa os lê para montar a árvore que os raios percorrem.
struct Triangles {
  VkDeviceAddress vertices = 0, indices = 0;  // índices já a partir do primeiro
  std::uint32_t stride = 0, corners = 0, count = 0;
};

// Uma árvore que ainda falta montar.
struct SolidWork {
  VkAccelerationStructureKHR target = VK_NULL_HANDLE;
  Triangles triangles;
  bool quick = false;  // só vale neste quadro: monta depressa
};

// Uma árvore vazia, do tamanho certo para estes triângulos.
[[nodiscard]] RaySolid makeSolid(const Device& device, const Triangles& triangles);
// Grava a montagem de várias. Devolve o rascunho delas, que precisa viver até a placa terminar.
[[nodiscard]] Buffer recordSolids(const Device& device, VkCommandBuffer commands,
                                  std::span<const SolidWork> works);

// A cena de um quadro para os raios. Cada quadro tem a sua, e a memória dela é reaproveitada.
class RaisedScene {
 public:
  explicit RaisedScene(const Device& device) : device_(device) {}
  RaisedScene(const RaisedScene&) = delete;
  RaisedScene& operator=(const RaisedScene&) = delete;
  ~RaisedScene();

  // Só quando a placa já terminou o quadro que a usava.
  void clear();
  void build(VkCommandBuffer commands, const Raise& raise, std::span<const RaySolid> solids,
             std::span<const Buffer> buffers, std::span<const Buffer> memories);
  // 0 enquanto não há uma.
  [[nodiscard]] VkDeviceAddress address() const { return address_; }

 private:
  // Uma árvore com lugar em um pedaço de memória que fica de um quadro para o outro.
  VkAccelerationStructureKHR place(VkAccelerationStructureTypeKHR type, VkDeviceSize size,
                                   const Buffer& memory, VkDeviceSize start);
  void grow(Buffer& buffer, VkDeviceSize size, VkBufferUsageFlags usage, bool mapped = false) const;
  std::vector<VkDeviceAddress> shape(VkCommandBuffer commands, const Raise& raise,
                                     std::span<const Buffer> buffers, std::span<const Buffer> memories);

  const Device& device_;
  Buffer shapes_, whole_, scratch_, instances_;
  std::vector<VkAccelerationStructureKHR> handles_;
  std::vector<Buffer> spent_;  // os rascunhos deste quadro
  VkDeviceAddress address_ = 0;
};

}  // namespace adam
