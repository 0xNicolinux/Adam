#pragma once
#include "core/json.hpp"
#include "render3d/vec.hpp"

namespace adam::editor {
inline three::V vector3(const J &a) {
  check(a.isArray() && a.size() == 3, "expected 3-vector");
  return {a[0].asFloat(), a[1].asFloat(), a[2].asFloat()};
}
inline J array3(three::V v) {
  J a;
  for (float x : {v.x, v.y, v.z})
    a.append(x);
  return a;
}
} // namespace adam::editor
