#include "fisica/rotation.hpp"

#include <Jolt/Math/Quat.h>

#include "estado/schema.hpp"
#include "estado/space.hpp"

namespace adam {

JPH::Quat quatOf(Vec3 turn) {
  const Quat q = quatFrom(turn);
  return {q.x, q.y, q.z, q.w};
}

Vec3 turnOf(JPH::Quat rotation) {
  return turnFrom({rotation.GetX(), rotation.GetY(), rotation.GetZ(), rotation.GetW()});
}

}  // namespace adam
