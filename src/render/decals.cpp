#include "render/decals.hpp"

#include <algorithm>
#include <cstddef>
#include <expected>
#include <format>
#include <utility>
#include <vector>

#include "base/error.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"
#include "render/assets.hpp"
#include "render/clusters.hpp"
#include "render/cull.hpp"
#include "render/frame_data.hpp"
#include "render/scene.hpp"
#include "render/shrink.hpp"

namespace adam {
namespace {

constexpr std::size_t maxDecals = 512;

}  // namespace

Result<void> addDecals(const Scene& scene, Assets& assets, FrameInput& input) {
  const Sight sight(input.frame.clip);
  std::vector<const Decal*> seen;
  std::vector<Ball> balls;
  for (const Decal& decal : scene.decals) {
    if (decal.show > 0 && sight.sees({.at = decal.at, .radius = length(decal.half)})) seen.push_back(&decal);
  }
  if (seen.size() > maxDecals) {
    return std::unexpected(Error{std::format("{} marcas à vista; o máximo é {}", seen.size(), maxDecals)});
  }
  std::ranges::stable_sort(seen, {},
                           [](const Decal* decal) { return std::pair(decal->layer, decal->id.slot); });
  for (const Decal* decal : seen) {
    const auto image = assets.texture(decal->image, Meaning::color);
    if (!image) return std::unexpected(image.error());
    const auto relief = assets.texture(decal->relief, Meaning::relief);
    if (!relief) return std::unexpected(relief.error());
    input.decals.push_back({.at = decal->at,
                            .show = decal->show,
                            .right = decal->right * (1 / decal->half.x),
                            .gloss = decal->gloss,
                            .up = decal->up * (1 / decal->half.y),
                            .metal = decal->metal,
                            .forward = decal->forward * (1 / decal->half.z),
                            .image = image->index,
                            .tint = decal->tint,
                            .relief = relief->index});
    balls.push_back({.at = decal->at, .radius = length(decal->half)});
    input.mirrors = input.mirrors || decal->gloss > 0 || decal->metal > 0;
  }
  input.decalClusters = clustersOf(input.frame.clip, scene.view.lens > 0, balls);
  return {};
}

}  // namespace adam
