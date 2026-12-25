#pragma once
#include <array>
#include <optional>
#include <string>
#include <vector>

#include "base/error.hpp"
#include "estado/schema.hpp"
#include "estado/world.hpp"
#include "render/matrix.hpp"

namespace adam {

struct Look {
  EntityId id;
  Vec3 at, scale, tint;
  std::array<Row, 3> rows{};  // do modelo para o mundo
  float glow = 0;
  std::string model, image, relief;
};

struct Lamp {
  EntityId id;
  Vec3 at, light;
  float reach = 0;
};

struct View {
  Vec3 eye, toward;
  float lens = 0, span = 0, exposure = 1;
  bool antialias = true;
};

// O mar e a onda. Os campos são os do componente wave.
struct Sea {
  Vec3 at;
  float age = 0, peel = 0, travel = 0, aging = 0, clarity = 1, seabed = 1;
  Vec3 deep, shallow;
};

// Um ponto do rastro na água. Os campos são os do componente wake.
struct WakePoint {
  EntityId id;
  float trail = 0, x = 0, skin = 0, breadth = 0, strength = 0, time = 0;
};

struct Sky {
  Vec3 sunFrom, sunLight, skyLight, groundLight, backdrop, zenith;
  bool dome = false;
  float clouds = 0;
};

// O que há para desenhar neste passo, tirado do estado. O desenho nunca escreve de volta.
struct Scene {
  View view;
  Sky sky;
  std::vector<Look> looks;
  std::vector<Lamp> lamps;
  std::optional<Sea> sea;
  std::vector<WakePoint> wakes;  // de cada rastro, do mais novo ao mais velho
  double seconds = 0;            // desde o começo da partida
};

[[nodiscard]] Result<Scene> readScene(const World& world);

}  // namespace adam
