#pragma once
#include <string>
#include <vector>

#include "base/error.hpp"
#include "estado/schema.hpp"
#include "estado/world.hpp"

namespace adam {

struct Look {
  Vec3 at, turn, scale, tint;
  float glow = 0;
  std::string model, image, relief;
};

struct Lamp {
  Vec3 at, light;
  float reach = 0;
};

struct View {
  Vec3 eye, toward;
  float lens = 0, span = 0, exposure = 1;
};

struct Sky {
  Vec3 sunFrom, sunLight, skyLight, groundLight, backdrop;
};

// O que há para desenhar neste passo, tirado do estado. O desenho nunca escreve de volta.
struct Scene {
  View view;
  Sky sky;
  std::vector<Look> looks;
  std::vector<Lamp> lamps;
};

[[nodiscard]] Result<Scene> readScene(const World& world);

}  // namespace adam
