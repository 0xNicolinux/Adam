#include "estado/space.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "base/math.hpp"
#include "estado/schema.hpp"

namespace adam {

Vec3 cross(Vec3 a, Vec3 b) {
  return {(a.y * b.z) - (a.z * b.y), (a.z * b.x) - (a.x * b.z), (a.x * b.y) - (a.y * b.x)};
}

float length(Vec3 v) { return std::sqrt(dot(v, v)); }

Vec3 normalized(Vec3 v) {
  const float size = length(v);
  return size > 0 ? v * (1 / size) : v;
}

Rows after(const Rows& a, const Rows& b) {
  Rows out{};
  for (std::size_t row = 0; row < 3; ++row) {
    for (std::size_t column = 0; column < 4; ++column) {
      for (std::size_t i = 0; i < 3; ++i) out[row][column] += a[row][i] * b[i][column];
    }
    out[row][3] += a[row][3];
  }
  return out;
}

Quat operator*(Quat a, Quat b) {
  return {(a.w * b.x) + (a.x * b.w) + (a.y * b.z) - (a.z * b.y),
          (a.w * b.y) - (a.x * b.z) + (a.y * b.w) + (a.z * b.x),
          (a.w * b.z) + (a.x * b.y) - (a.y * b.x) + (a.z * b.w),
          (a.w * b.w) - (a.x * b.x) - (a.y * b.y) - (a.z * b.z)};
}

Vec3 operator*(Quat q, Vec3 v) {
  const Vec3 n{q.x, q.y, q.z};
  const Vec3 t = cross(n, v) * 2;
  return v + t * q.w + cross(n, t);
}

Quat normalized(Quat q) {
  const float size = std::sqrt((q.x * q.x) + (q.y * q.y) + (q.z * q.z) + (q.w * q.w));
  // Escrito assim, um número inválido também cai fora.
  if (!(size > 1e-12F && std::isfinite(size))) return {};
  return {q.x / size, q.y / size, q.z / size, q.w / size};
}

Quat around(Vec3 axis, float angle) {
  const Vec3 n = axis * static_cast<float>(adam::sin(angle / 2));
  return {n.x, n.y, n.z, static_cast<float>(adam::cos(angle / 2))};
}

Quat between(Vec3 a, Vec3 b) {
  a = normalized(a);
  b = normalized(b);
  const float close = dot(a, b);
  if (close < -0.9999F) {
    // Opostas: qualquer eixo atravessado serve.
    const Vec3 side = cross(a, std::abs(a.x) < 0.7F ? Vec3{1, 0, 0} : Vec3{0, 1, 0});
    return around(normalized(side), 3.14159265F);
  }
  const Vec3 n = cross(a, b);
  return normalized(Quat{n.x, n.y, n.z, 1 + close});
}

Quat mix(Quat a, Quat b, float t) {
  float close = (a.x * b.x) + (a.y * b.y) + (a.z * b.z) + (a.w * b.w);
  if (close < 0) {
    b = {-b.x, -b.y, -b.z, -b.w};
    close = -close;
  }
  float partA = 1 - t;
  float partB = t;
  if (close < 0.9995F) {
    const double angle = adam::acos(std::min(close, 1.0F));
    const double whole = adam::sin(angle);
    partA = static_cast<float>(adam::sin(angle * partA) / whole);
    partB = static_cast<float>(adam::sin(angle * partB) / whole);
  }
  return normalized(Quat{(a.x * partA) + (b.x * partB), (a.y * partA) + (b.y * partB),
                         (a.z * partA) + (b.z * partB), (a.w * partA) + (b.w * partB)});
}

Quat quatFrom(Vec3 turn) {
  const double x = turn.x;
  const double y = turn.y;
  const double z = turn.z;
  const double angle = std::sqrt((x * x) + (y * y) + (z * z));
  if (!(angle >= 1e-12)) return {};
  const double scale = adam::sin(angle / 2) / angle;
  return normalized(Quat{static_cast<float>(x * scale), static_cast<float>(y * scale),
                         static_cast<float>(z * scale), static_cast<float>(adam::cos(angle / 2))});
}

Vec3 turnFrom(Quat q) {
  // Um giro tem dois quatérnions; o de w positivo é o caminho mais curto.
  const double sign = q.w < 0 ? -1 : 1;
  const double x = q.x * sign;
  const double y = q.y * sign;
  const double z = q.z * sign;
  const double size = std::sqrt((x * x) + (y * y) + (z * z));
  if (size < 1e-12) return {};
  const double scale = 2 * adam::atan2(size, q.w * sign) / size;
  return {static_cast<float>(x * scale), static_cast<float>(y * scale), static_cast<float>(z * scale)};
}

Placed operator*(const Placed& parent, const Placed& child) {
  return {.turn = parent.turn * child.turn, .at = parent.at + parent.turn * child.at};
}

Rows rowsOf(const Placed& placed) {
  const Vec3 x = placed.turn * Vec3{1, 0, 0};
  const Vec3 y = placed.turn * Vec3{0, 1, 0};
  const Vec3 z = placed.turn * Vec3{0, 0, 1};
  const Vec3 at = placed.at;
  return {{{x.x, y.x, z.x, at.x}, {x.y, y.y, z.y, at.y}, {x.z, y.z, z.z, at.z}}};
}

}  // namespace adam
