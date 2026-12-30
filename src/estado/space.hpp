#pragma once
#include <array>

#include "estado/schema.hpp"

namespace adam {

[[nodiscard]] constexpr Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
[[nodiscard]] constexpr Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
[[nodiscard]] constexpr Vec3 operator*(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
[[nodiscard]] constexpr float dot(Vec3 a, Vec3 b) { return (a.x * b.x) + (a.y * b.y) + (a.z * b.z); }
[[nodiscard]] Vec3 cross(Vec3 a, Vec3 b);
[[nodiscard]] float length(Vec3 v);
// Vetor nulo continua nulo.
[[nodiscard]] Vec3 normalized(Vec3 v);

using Row = std::array<float, 4>;
// Leva um ponto (x, y, z, 1) de um lugar a outro: cada componente é o produto de uma linha por ele.
using Rows = std::array<Row, 3>;
// Primeiro b, depois a.
[[nodiscard]] Rows after(const Rows& a, const Rows& b);

// Um giro. Todas estas contas dão o mesmo em qualquer sistema, e podem afetar a partida.
struct Quat {
  float x = 0, y = 0, z = 0, w = 1;
  bool operator==(const Quat&) const = default;
};
// Primeiro b, depois a.
[[nodiscard]] Quat operator*(Quat a, Quat b);
[[nodiscard]] Vec3 operator*(Quat q, Vec3 v);
[[nodiscard]] constexpr Quat inverse(Quat q) { return {-q.x, -q.y, -q.z, q.w}; }
// O giro nulo vira o que não gira nada.
[[nodiscard]] Quat normalized(Quat q);
// Em volta de um eixo de comprimento 1.
[[nodiscard]] Quat around(Vec3 axis, float angle);
// O menor giro que leva a direção a até b.
[[nodiscard]] Quat between(Vec3 a, Vec3 b);
// A parte t do caminho mais curto de a até b.
[[nodiscard]] Quat mix(Quat a, Quat b, float t);

// turn, o eixo vezes o ângulo, e o giro que ele descreve.
[[nodiscard]] Quat quatFrom(Vec3 turn);
[[nodiscard]] Vec3 turnFrom(Quat q);

// Um lugar com direção.
struct Placed {
  Quat turn;
  Vec3 at;
};
// O lugar de child, que é dado em relação a parent.
[[nodiscard]] Placed operator*(const Placed& parent, const Placed& child);
[[nodiscard]] Rows rowsOf(const Placed& placed);

}  // namespace adam
