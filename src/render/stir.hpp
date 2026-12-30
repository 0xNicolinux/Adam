#pragma once
#include <unordered_map>
#include <utility>
#include <vector>

#include "estado/schema.hpp"
#include "render/looks.hpp"
#include "render/scene.hpp"

namespace adam {

// O que da luz de um quadro o seguinte precisa lembrar.
struct KnownLight {
  Vec3 sun, sky, ground;
  std::vector<std::pair<EntityId, Vec3>> lamps;  // em ordem de lugar
};
[[nodiscard]] KnownLight lightOf(const Scene& scene);

// A luz mudou de repente, ou algo grande surgiu ou sumiu à vista: o que os quadros anteriores somaram da luz
// rebatida já não vale.
[[nodiscard]] bool stirred(const KnownLight& light, const KnownLooks& looks, const Scene& now);

}  // namespace adam
