#pragma once
#include "render/frame_data.hpp"
#include "render/scene.hpp"

namespace adam {

// Em que hora do quadro se desenham as águas e o que deixa ver através. Uma água atrás de outra vem antes, e
// um transparente dentro ou atrás de uma água vem antes dela, para ser visto por ela. Preenche
// input.poolLayers e o stage de input.veils.
void setStages(const Scene& scene, FrameInput& input);

}  // namespace adam
