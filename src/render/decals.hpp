#pragma once
#include "base/error.hpp"
#include "render/assets.hpp"
#include "render/frame_data.hpp"
#include "render/scene.hpp"

namespace adam {

// As marcas à vista, na ordem em que uma cobre a outra, e que pedaços da vista cada uma toca.
[[nodiscard]] Result<void> addDecals(const Scene& scene, Assets& assets, FrameInput& input);

}  // namespace adam
