#pragma once
#include "render3d/vec.hpp"
#include <memory>
#include <vector>
namespace adam::three {
struct Box {
  V center, size;
  unsigned color;
};
struct Motion {
  V feet;
  bool grounded;
  int contacts;
};
class World {
  struct Impl;
  std::unique_ptr<Impl> impl;

public:
  World(const std::vector<Box> &solids, V feet);
  ~World();
  Motion move(V velocity, float seconds);
  float ray(V origin, V direction, float length) const;
};
} // namespace adam::three
