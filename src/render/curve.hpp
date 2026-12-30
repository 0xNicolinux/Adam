#pragma once
#include "estado/schema.hpp"
#include "render/frame_data.hpp"
#include "render/scene.hpp"

namespace adam {

// O planeta é redondo só no desenho: tudo baixa com o quadrado da distância até a câmera, e as regras do jogo
// continuam num mundo plano. Igual a rounded() em shaders/scene.slang.
struct Curve {
  Vec3 eye;
  float bend = 0;  // 1 sobre o raio; 0 = plano

  [[nodiscard]] float drop(Vec3 at) const;
  [[nodiscard]] Vec3 rounded(Vec3 at) const { return at - Vec3{0, drop(at), 0}; }
  [[nodiscard]] Vec3 unrounded(Vec3 at) const { return at + Vec3{0, drop(at), 0}; }
  // A esfera que contém a de um objeto depois de baixado.
  [[nodiscard]] Ball rounded(const Ball& ball) const;
};
[[nodiscard]] Curve curveOf(const Scene& scene);
[[nodiscard]] Curve curveOf(const FrameData& frame);

// Baixa o que a CPU põe no lugar: lâmpadas, marcas e pedaços de neblina. O resto é por vértice.
void roundOff(Scene& scene);

}  // namespace adam
