#pragma once
#include <cstdint>
#include <vector>

namespace adam {

// Largura e altura em pixels.
struct Extent {
  std::uint32_t width = 0, height = 0;
  bool operator==(const Extent&) const = default;
};

// Quatro bytes por pixel: vermelho, verde, azul e opacidade, de cima para baixo.
struct Image {
  Extent extent;
  std::vector<std::uint8_t> rgba;
};

}  // namespace adam
