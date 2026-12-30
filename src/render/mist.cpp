#include "render/mist.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>

#include "estado/schema.hpp"
#include "estado/space.hpp"
#include "render/frame_data.hpp"
#include "render/scene.hpp"

namespace adam {
namespace {

// A neblina com sombras vai até aqui; daí em diante ela é uma conta simples.
constexpr float farthest = 160;
constexpr std::size_t maxFogs = 32;

FogData fogOf(const Fog& fog) {
  const Vec3 half{std::max(fog.size.x / 2, 0.01F), std::max(fog.size.y / 2, 0.01F),
                  std::max(fog.size.z / 2, 0.01F)};
  return {.at = fog.at,
          .thick = 1 / fog.sight,
          .right = fog.right * (1 / half.x),
          .edge = fog.edge,
          .up = fog.up * (1 / half.y),
          .forward = fog.forward * (1 / half.z),
          .color = fog.color};
}

}  // namespace

void turnMist(MistData& mist, std::uint32_t turn) {
  // Os primeiros quadros pesam mais, para a imagem não nascer com o sorteio de um só.
  mist.part = std::max(1 / static_cast<float>(turn + 1), 0.05F);
  mist.turn = turn % 64;
}

void addMist(const Scene& scene, FrameInput& input) {
  const Mist& mist = scene.mist;
  if (mist.sight <= 0 && scene.fogs.empty()) return;
  MistData data{.color = mist.color,
                .thick = mist.sight > 0 ? 1 / mist.sight : 0,
                .wind = mist.wind,
                .top = mist.top,
                .fade = mist.fade,
                .patches = mist.patches,
                .patchSize = mist.patchSize,
                .forward = mist.forward};
  const float away = length(scene.view.toward - scene.view.eye);
  if (scene.view.lens > 0) {
    data.near = 0;
    data.far = farthest;
    data.curve = 5;
  } else {
    // Sem perspectiva, vale o que está em volta do que a câmera olha.
    data.near = away - (scene.view.span * 1.5F);
    data.far = away + (scene.view.span * 1.5F);
  }
  for (const Fog& fog : scene.fogs) {
    if (input.fogs.size() < maxFogs) input.fogs.push_back(fogOf(fog));
  }
  data.count = static_cast<std::uint32_t>(input.fogs.size());
  input.mist = data;
}

}  // namespace adam
