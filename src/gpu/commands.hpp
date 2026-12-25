#pragma once
#include <cstddef>
#include <cstdint>
#include <span>

#include "gpu/graph.hpp"
#include "gpu/types.hpp"

namespace adam {

class Frame;

// O que uma passada pode pedir à placa.
class Commands {
 public:
  explicit Commands(Frame& frame) : frame_(frame) {}

  void area(Rect rect);
  void use(PipelineId pipeline);
  // Até 128 bytes, lidos pelo shader como parâmetro.
  void push(std::span<const std::byte> bytes);
  void draw(std::uint32_t vertices, std::uint32_t instances = 1);
  void drawIndexed(BufferId indices, std::uint32_t count, std::uint32_t instances);

  // Dados que valem só neste quadro. Devolve o endereço que o shader segue.
  [[nodiscard]] std::uint64_t upload(std::span<const std::byte> bytes);
  [[nodiscard]] std::uint64_t address(BufferId buffer) const;
  [[nodiscard]] TextureId texture(GraphTexture texture) const;

 private:
  Frame& frame_;
};

}  // namespace adam
