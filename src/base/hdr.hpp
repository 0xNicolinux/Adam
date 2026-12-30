#pragma once
#include <cstddef>
#include <span>
#include <vector>

#include "base/error.hpp"
#include "base/image.hpp"

namespace adam {

// Luz sem teto: três números por ponto, de cima para baixo.
struct Light {
  Extent extent;
  std::vector<float> rgb;
};

// Uma imagem Radiance (.hdr), com ou sem compressão.
[[nodiscard]] Result<Light> readHdr(std::span<const std::byte> file);

}  // namespace adam
