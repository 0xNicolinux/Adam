#pragma once
#include <array>

#include "estado/schema.hpp"
#include "estado/space.hpp"  // IWYU pragma: export

namespace adam {

// Por linhas: cada componente do resultado é o produto de uma linha pelo ponto (x, y, z, 1).
using Matrix = std::array<Row, 4>;

[[nodiscard]] Matrix operator*(const Matrix& a, const Matrix& b);

// Do modelo para o mundo: escala, giro (eixo com o ângulo no comprimento) e posição.
[[nodiscard]] Rows placement(Vec3 at, Vec3 turn, Vec3 scale);
// Do mundo para a câmera, que olha para -z.
// tilt: quantos graus a câmera se inclina para a direita.
[[nodiscard]] Matrix lookAt(Vec3 eye, Vec3 target, float tilt = 0);
// Profundidade 1 no plano mais perto e 0 no infinito: assim a precisão sobra ao longe.
[[nodiscard]] Matrix perspective(float scaleX, float scaleY, float near);
// Sem perspectiva: metade da largura e da altura, e o trecho visível à frente. 1 perto, 0 longe.
[[nodiscard]] Matrix parallel(float halfWidth, float halfHeight, float near, float far);

}  // namespace adam
