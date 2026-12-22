// Cápsula e raios do Jolt: queda, apoio, salto, parede e repetição.
#include "physics/world.hpp"
#include <cmath>
#include <stdexcept>
#include <vector>
using namespace adam::three;
static void expect(bool ok, const char *why) {
  if (!ok)
    throw std::runtime_error(why);
}
static const std::vector<Box> solids{{{0, -.5f, 0}, {20, 1, 20}, 0},
                                     {{0, 2, 3}, {20, 4, 1}, 0}};
static Motion walk(World &world, V velocity, int steps) {
  Motion m{};
  for (int n = 0; n < steps; ++n)
    m = world.move(velocity, 1.f / 60);
  return m;
}
int main() {
  World world(solids, {0, 2, 0});
  auto land = walk(world, {0, -5, 0}, 60);
  expect(land.grounded && std::abs(land.feet.y) < .03f, "queda e apoio");
  auto jump = walk(world, {0, 4, 0}, 15);
  expect(!jump.grounded && jump.feet.y > .9f, "salto");
  walk(world, {0, -6, 0}, 40);
  auto wall = walk(world, {0, -1, 8}, 100);
  expect(wall.feet.z > 2 && wall.feet.z < 2.2f && wall.contacts >= 2,
         "parede");
  expect(std::abs(world.ray({0, 1, 0}, {0, 0, 1}, 10) - 2.5f) < .01f,
         "raio na parede");
  expect(world.ray({0, 1, 0}, {0, 0, -1}, 5) == 5, "raio livre");
  World again(solids, {0, 2, 0});
  World other(solids, {0, 2, 0});
  auto a = walk(again, {1, -3, 4}, 90), b = walk(other, {1, -3, 4}, 90);
  expect(a.feet == b.feet && a.grounded == b.grounded, "determinismo");
}
