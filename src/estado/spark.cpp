#include "estado/spark.hpp"

#include <cmath>

#include "estado/schema.hpp"
#include "estado/space.hpp"

namespace adam {

Behind behind(Vec3 at, Vec3 drift, Vec3 veer, float age) {
  const float pace = length(veer);
  if (pace < 1e-4F) return {.at = at - (drift * age), .turn = {}};
  const Vec3 axis = veer * (1 / pace);
  const float angle = pace * age;
  const Vec3 along = axis * dot(axis, drift);
  const Vec3 across = drift - along;
  const Vec3 path = (along * age) + (across * (std::sin(angle) / pace)) -
                    (cross(axis, across) * ((1 - std::cos(angle)) / pace));
  return {.at = at - path, .turn = around(axis, -angle)};
}

Travelled travelled(float drag, float age) {
  if (drag < 0.01F) return {.went = age, .fell = age * age * 0.5F};
  const float went = (1 - std::exp(-drag * age)) / drag;
  return {.went = went, .fell = (age - went) / drag};
}

}  // namespace adam
