#include "fisica/rotation.hpp"

#include <Jolt/Math/Quat.h>

#include <cmath>

#include "base/math.hpp"
#include "estado/schema.hpp"

namespace adam {

JPH::Quat quatOf(Vec3 turn) {
  const double x = turn.x;
  const double y = turn.y;
  const double z = turn.z;
  const double angle = std::sqrt((x * x) + (y * y) + (z * z));
  if (angle < 1e-12) return JPH::Quat::sIdentity();
  const double scale = sin(angle / 2) / angle;
  return JPH::Quat(static_cast<float>(x * scale), static_cast<float>(y * scale),
                   static_cast<float>(z * scale), static_cast<float>(cos(angle / 2)))
      .Normalized();
}

Vec3 turnOf(JPH::Quat rotation) {
  // Uma rotação tem dois quatérnions; o de w positivo é o giro mais curto.
  const double sign = rotation.GetW() < 0 ? -1 : 1;
  const double x = rotation.GetX() * sign;
  const double y = rotation.GetY() * sign;
  const double z = rotation.GetZ() * sign;
  const double length = std::sqrt((x * x) + (y * y) + (z * z));
  if (length < 1e-12) return {};
  const double scale = 2 * atan2(length, rotation.GetW() * sign) / length;
  return {static_cast<float>(x * scale), static_cast<float>(y * scale), static_cast<float>(z * scale)};
}

}  // namespace adam
