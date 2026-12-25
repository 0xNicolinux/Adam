#pragma once
#include <cstdint>

#include "base/error.hpp"
#include "render/frame_data.hpp"
#include "render/scene.hpp"

namespace adam {

constexpr std::uint32_t atlasSize = 4096;

// Divide o atlas de sombras: um quarto para o sol e o resto para seis vistas por lâmpada.
// Preenche views e lamps de input.
[[nodiscard]] Result<void> addLights(const Scene& scene, FrameInput& input);

}  // namespace adam
