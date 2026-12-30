#pragma once
#include <functional>
#include <string>

#include "base/error.hpp"
#include "gpu/types.hpp"
#include "render/cull.hpp"
#include "render/frame_data.hpp"
#include "render/scene.hpp"

namespace adam {

// Põe em ordem, do mais longe ao mais perto, tudo o que deixa ver através: objetos e partículas. Preenche
// veils e emitters de input, que já tem os objetos e a câmera.
[[nodiscard]] Result<void> sortVeils(const Scene& scene,
                                     const std::function<Result<TextureId>(const std::string&)>& texture,
                                     const Slack& slack, FrameInput& input);

}  // namespace adam
