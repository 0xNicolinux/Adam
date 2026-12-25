#include "render/lights.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>

#include "base/error.hpp"
#include "estado/schema.hpp"
#include "gpu/types.hpp"
#include "render/frame_data.hpp"
#include "render/matrix.hpp"
#include "render/scene.hpp"

namespace adam {
namespace {

constexpr std::uint32_t sunSize = atlasSize / 2;
constexpr std::size_t maxLamps = 8;
constexpr float lampNear = 0.05F;
// Folga em volta de cada pedaço, em pontos. Cobre a borda macia e o deslocamento de surfaces.slang; com
// menos, aparecem riscos de luz onde duas vistas se encontram.
constexpr float border = 12;

ShadowView shadowView(const Matrix& matrix, Rect tile, float texel) {
  constexpr float whole = atlasSize;
  return {.data = {.matrix = matrix,
                   .tile = {static_cast<float>(tile.x) / whole, static_cast<float>(tile.y) / whole,
                            static_cast<float>(tile.width) / whole, static_cast<float>(tile.height) / whole},
                   .texel = {texel, 0, 0, 0}},
          .tile = tile};
}

Matrix sunMatrix(const Scene& scene, float radius) {
  const Matrix camera = lookAt(scene.view.toward + scene.sky.sunFrom * (radius * 2), scene.view.toward);
  return parallel(radius, radius, 0, radius * 4) * camera;
}

// O sol enxerga uma esfera que contém a cena, até um limite: além dele a sombra ficaria borrada.
ShadowView sceneSunView(const Scene& scene) {
  constexpr float farthest = 30;
  float radius = 1;
  for (const Look& look : scene.looks) {
    radius = std::max(radius, length(look.at - scene.view.toward) + (length(look.scale) / 2));
  }
  radius = std::min(radius, farthest);
  return shadowView(sunMatrix(scene, radius), {.width = sunSize, .height = sunSize},
                    2 * radius / static_cast<float>(sunSize));
}

// O pedaço de número index entre os das lâmpadas, que ocupam os três quartos que o sol não usa.
Rect lampTile(std::uint32_t index, std::uint32_t size) {
  const std::uint32_t side = sunSize / size;
  const std::uint32_t inQuarter = index % (side * side);
  const std::uint32_t quarter = (index / (side * side)) + 1;
  return {.x = ((quarter % 2) * sunSize) + ((inQuarter % side) * size),
          .y = ((quarter / 2) * sunSize) + ((inQuarter / side) * size),
          .width = size,
          .height = size};
}

}  // namespace

ShadowViewData sunView(const Scene& scene, float radius, std::uint32_t size) {
  // O segundo número do texel é quantos metros a profundidade de 0 a 1 cobre.
  return {.matrix = sunMatrix(scene, radius),
          .tile = {0, 0, 1, 1},
          .texel = {2 * radius / static_cast<float>(size), radius * 4, 0, 0}};
}

Result<void> addLights(const Scene& scene, FrameInput& input) {
  if (scene.lamps.size() > maxLamps) {
    return std::unexpected(
        Error{std::format("{} lâmpadas; por enquanto o máximo é {}", scene.lamps.size(), maxLamps)});
  }
  input.views.push_back(sceneSunView(scene));
  const std::uint32_t size = scene.lamps.size() <= 2 ? sunSize / 2 : sunSize / 4;
  const float zoom = 1 - (2 * border / static_cast<float>(size));
  constexpr std::array<Vec3, 6> faces = {
      {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}};
  std::uint32_t used = 0;
  for (const Lamp& lamp : scene.lamps) {
    input.lamps.push_back({.at = lamp.at,
                           .reach = lamp.reach,
                           .light = lamp.light,
                           .firstView = static_cast<std::uint32_t>(input.views.size())});
    for (const Vec3 face : faces) {
      const Matrix matrix = perspective(zoom, zoom, lampNear) * lookAt(lamp.at, lamp.at + face);
      input.views.push_back(
          shadowView(matrix, lampTile(used++, size), 2 / (static_cast<float>(size) * zoom)));
    }
  }
  return {};
}

}  // namespace adam
