#include "render/curve.hpp"

#include <cmath>

#include "estado/schema.hpp"
#include "render/frame_data.hpp"
#include "render/scene.hpp"

namespace adam {

float Curve::drop(Vec3 at) const {
  const float x = at.x - eye.x;
  const float z = at.z - eye.z;
  return ((x * x) + (z * z)) * bend / 2;
}

Ball Curve::rounded(const Ball& ball) const {
  if (bend <= 0) return ball;
  const float away = std::hypot(ball.at.x - eye.x, ball.at.z - eye.z);
  const float slack = ((2 * away * ball.radius) + (ball.radius * ball.radius)) * bend / 2;
  return {.at = rounded(ball.at), .radius = ball.radius + slack};
}

Curve curveOf(const Scene& scene) {
  // Sem perspectiva não há horizonte, e a onda que quebra já vem com o mar dela, plano.
  const bool flat = scene.view.lens <= 0 || !scene.seas.empty();
  return {.eye = scene.view.eye, .bend = flat ? 0 : scene.sky.bend};
}

Curve curveOf(const FrameData& frame) {
  return {.eye = {frame.eye[0], frame.eye[1], frame.eye[2]}, .bend = frame.bend};
}

void roundOff(Scene& scene) {
  const Curve curve = curveOf(scene);
  if (curve.bend <= 0) return;
  for (Lamp& lamp : scene.lamps) lamp.at = curve.rounded(lamp.at);
  for (Decal& decal : scene.decals) decal.at = curve.rounded(decal.at);
  for (Fog& fog : scene.fogs) fog.at = curve.rounded(fog.at);
}

}  // namespace adam
