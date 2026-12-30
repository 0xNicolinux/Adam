#pragma once
#include "base/error.hpp"
#include "render/assets.hpp"
#include "render/frame_data.hpp"

namespace adam {

// A cena que os raios dos reflexos percorrem: input.rays, a partir de input.batches. Quem segue ossos entra
// do mais perto ao mais longe, até um limite, porque a forma dele é montada de novo a cada quadro.
Result<void> addRays(Assets& assets, FrameInput& input);

}  // namespace adam
