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
// Por linhas: cada componente do resultado é o produto de uma linha pelo ponto (x, y, z, 1).
using Matrix = std::array<Row, 4>;

[[nodiscard]] Matrix operator*(const Matrix& a, const Matrix& b);

// Do modelo para o mundo: escala, giro (eixo com o ângulo no comprimento) e posição.
[[nodiscard]] std::array<Row, 3> placement(Vec3 at, Vec3 turn, Vec3 scale);
// Do mundo para a câmera, que olha para -z.
[[nodiscard]] Matrix lookAt(Vec3 eye, Vec3 target);
// Profundidade 1 no plano mais perto e 0 no infinito: assim a precisão sobra ao longe.
[[nodiscard]] Matrix perspective(float scaleX, float scaleY, float near);
// Sem perspectiva: metade da largura e da altura, e o trecho visível à frente. 1 perto, 0 longe.
[[nodiscard]] Matrix parallel(float halfWidth, float halfHeight, float near, float far);

}  // namespace adam
