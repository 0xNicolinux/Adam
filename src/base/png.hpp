#pragma once
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "base/error.hpp"
#include "base/image.hpp"

namespace adam {

constexpr std::uint32_t maxImageSide = 16384;

[[nodiscard]] Result<Image> readPng(std::span<const std::byte> file);
// A altura de cada ponto, de 0 a 1, de cima para baixo: o tom de uma imagem cinza, com 8 ou 16 bits.
struct Heights {
  Extent extent;
  std::vector<float> values;
};
[[nodiscard]] Result<Heights> readHeights(std::span<const std::byte> file);
// raw: sem filtro e quase sem comprimir. O arquivo é maior, e um script o lê muito mais rápido.
[[nodiscard]] Result<std::vector<std::byte>> writePng(const Image& image, bool raw = false);

}  // namespace adam
