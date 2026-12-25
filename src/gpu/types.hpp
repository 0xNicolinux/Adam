#pragma once
#include <cstdint>
#include <optional>
#include <span>

namespace adam {

enum class Format : std::uint8_t {
  color,  // 8 bits por canal, já na curva da tela
  hdr,    // luz de verdade, sem teto, em 16 bits
  depth
};

struct Rect {
  std::uint32_t x = 0, y = 0, width = 0, height = 0;
};

// O número é o lugar na lista de texturas que todo shader enxerga. O 0 é um ponto branco.
struct TextureId {
  std::uint32_t index = 0;
};
struct BufferId {
  std::uint32_t index = 0;
};
struct PipelineId {
  std::uint32_t index = 0;
};

// Um jeito de desenhar triângulos. Mais perto = profundidade maior.
struct PipelineSpec {
  std::span<const std::uint32_t> code;  // SPIR-V
  const char* vertex;
  const char* fragment;
  std::optional<Format> color;
  std::optional<Format> depth;
  // Mistura com o que já está lá, na proporção do alfa, e não esconde o que vier depois.
  bool blend = false;
};

}  // namespace adam
