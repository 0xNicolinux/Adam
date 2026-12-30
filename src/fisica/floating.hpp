#pragma once
#include <cstdint>
#include <vector>

#include "base/error.hpp"
#include "estado/schema.hpp"
#include "estado/wave.hpp"
#include "estado/world.hpp"
#include "fisica/jolt_world.hpp"
#include "fisica/volumes.hpp"
#include "fisica/wakes.hpp"

namespace adam {

// Quem boia: a cada passo, a água empurra cada parte do corpo que está nela.
class Floating {
 public:
  Floating(JoltWorld& jolt, const Schema& schema);

  // Antes de a física andar, com os corpos já nela. shape é o corte da onda, se o jogo tiver uma.
  Result<void> step(World& world, const WaveShape* shape, Vec3 gravity);

 private:
  JoltWorld& jolt_;
  std::uint64_t mask_ = 0;
  std::uint32_t rest_ = 0, drag_ = 0, leak_ = 0, full_ = 0, wet_ = 0;
  Volumes volumes_;
  Wakes wakes_;
  std::vector<EntityId> found_;
};

}  // namespace adam
