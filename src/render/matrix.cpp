#include "render/matrix.hpp"

#include <array>
#include <cmath>
#include <cstddef>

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

Matrix operator*(const Matrix& a, const Matrix& b) {
  Matrix out{};
  for (std::size_t row = 0; row < 4; ++row) {
    for (std::size_t column = 0; column < 4; ++column) {
      for (std::size_t i = 0; i < 4; ++i) out[row][column] += a[row][i] * b[i][column];
    }
  }
  return out;
}

std::array<Row, 3> placement(Vec3 at, Vec3 turn, Vec3 scale) {
  const float angle = length(turn);
  const Vec3 n = normalized(turn);
  const float c = std::cos(angle);
  const float s = std::sin(angle);
  // Para onde vai cada eixo do modelo (fórmula de Rodrigues).
  const auto spun = [&](Vec3 v) { return v * c + cross(n, v) * s + n * (dot(n, v) * (1 - c)); };
  const Vec3 x = spun({1, 0, 0}) * scale.x;
  const Vec3 y = spun({0, 1, 0}) * scale.y;
  const Vec3 z = spun({0, 0, 1}) * scale.z;
  return {{{x.x, y.x, z.x, at.x}, {x.y, y.y, z.y, at.y}, {x.z, y.z, z.z, at.z}}};
}

Matrix lookAt(Vec3 eye, Vec3 target) {
  const Vec3 back = normalized(eye - target);
  // Olhando reto para cima ou para baixo, "em cima" da tela é o fundo da cena.
  const Vec3 up = std::abs(back.y) > 0.9999F ? Vec3{0, 0, -1} : Vec3{0, 1, 0};
  const Vec3 right = normalized(cross(up, back));
  const Vec3 top = cross(back, right);
  return {{{right.x, right.y, right.z, -dot(right, eye)},
           {top.x, top.y, top.z, -dot(top, eye)},
           {back.x, back.y, back.z, -dot(back, eye)},
           {0, 0, 0, 1}}};
}

Matrix perspective(float scaleX, float scaleY, float near) {
  return {{{scaleX, 0, 0, 0}, {0, scaleY, 0, 0}, {0, 0, 0, near}, {0, 0, -1, 0}}};
}

Matrix parallel(float halfWidth, float halfHeight, float near, float far) {
  const float depth = 1 / (far - near);
  return {{{1 / halfWidth, 0, 0, 0}, {0, 1 / halfHeight, 0, 0}, {0, 0, depth, far * depth}, {0, 0, 0, 1}}};
}

}  // namespace adam
