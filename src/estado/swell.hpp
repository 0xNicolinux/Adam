#pragma once
#include <array>
#include <cstddef>

#include "base/error.hpp"
#include "estado/schema.hpp"
#include "estado/world.hpp"

namespace adam {

// As ondulações que cruzam o mar. Cada uma ergue e baixa a água inteira, com as ondas que quebram em cima
// dela. Iguais em shaders/wave.slang.
struct Swells {
  static constexpr std::size_t most = 4;
  struct One {
    double x = 0, z = 0;  // rumo, em giros por metro
    double pace = 0;      // giros por segundo
    double height = 0;    // do meio até a crista
  };
  // A altura num lugar da cena, visto de cima, e para onde ela sobe.
  struct Rise {
    double height = 0, slopeX = 0, slopeZ = 0, speed = 0;
  };
  std::array<One, most> list{};
  std::size_t count = 0;
  double seconds = 0;  // desde o começo da partida

  [[nodiscard]] Rise at(double x, double z) const;
};

[[nodiscard]] Result<Swells> readSwells(const World& world);

}  // namespace adam
