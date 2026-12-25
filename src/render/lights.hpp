#pragma once
#include <cstdint>

#include "base/error.hpp"
#include "render/frame_data.hpp"
#include "render/scene.hpp"

namespace adam {

constexpr std::uint32_t atlasSize = 4096;
constexpr std::uint32_t waterShadowSize = 2048;

// O sol sobre radius metros em volta do ponto que a câmera olha, em uma imagem inteira de lado size.
[[nodiscard]] ShadowViewData sunView(const Scene& scene, float radius, std::uint32_t size);

// Divide o atlas de sombras: um quarto para o sol e o resto para seis vistas por lâmpada.
// Preenche views e lamps de input.
[[nodiscard]] Result<void> addLights(const Scene& scene, FrameInput& input);

}  // namespace adam
