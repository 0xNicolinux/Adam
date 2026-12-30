#pragma once
#include <cstddef>
#include <cstdint>

#include "base/error.hpp"
#include "gpu/types.hpp"
#include "render/cull.hpp"
#include "render/frame_data.hpp"
#include "render/scene.hpp"

namespace adam {

constexpr std::uint32_t atlasSize = 4096;
constexpr std::uint32_t waterShadowSize = 2048;
// A sombra do sol é desenhada em quatro alcances, cada um maior e menos nítido que o anterior.
constexpr std::size_t cascades = sunViews;

// O sol sobre radius metros em volta do ponto que a câmera olha, em uma imagem inteira de lado size.
[[nodiscard]] ShadowViewData sunView(const Scene& scene, float radius, std::uint32_t size);

// Escolhe as vistas de sombra do sol e das lâmpadas, quem aparece em cada uma e quais lâmpadas alcançam
// cada pedaço da tela. slack é a folga da câmera: a sombra usa a mesma versão da malha que ela vê, senão a
// coisa faz sombra em si mesma. Preenche views, lamps e clusters de input, que já tem os objetos e a câmera.
[[nodiscard]] Result<void> addLights(const Scene& scene, float aspect, const Slack& slack, FrameInput& input);

}  // namespace adam
