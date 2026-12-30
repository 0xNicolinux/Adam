#pragma once
// Primeiro, como o Jolt pede.
#include <Jolt/Jolt.h>
//
#include <Jolt/Math/Quat.h>

#include "estado/schema.hpp"

namespace adam {

// turn é o eixo do giro com o ângulo, em radianos, no comprimento.
[[nodiscard]] JPH::Quat quatOf(Vec3 turn);
[[nodiscard]] Vec3 turnOf(JPH::Quat rotation);

[[nodiscard]] inline JPH::Vec3 joltOf(Vec3 v) { return {v.x, v.y, v.z}; }
[[nodiscard]] inline Vec3 vecOf(JPH::Vec3 v) { return {v.GetX(), v.GetY(), v.GetZ()}; }

}  // namespace adam
