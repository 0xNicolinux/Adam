#include "render/rays.hpp"

#include <algorithm>
#include <cstdint>
#include <expected>
#include <utility>
#include <vector>

#include "base/error.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"
#include "render/assets.hpp"
#include "render/frame_data.hpp"
#include "render/levels.hpp"

namespace adam {
namespace {

// O que segue ossos: até quantos triângulos cada um e todos juntos, e quantas fileiras de vértices.
constexpr std::uint32_t mostEach = 12'000, mostPosed = 300'000, mostRows = 1024;

struct Waiting {
  float away = 0;
  std::uint32_t batch = 0, instance = 0;
};

// Só um objeto inteiro para um raio sem perguntar nada ao shader.
bool isSolid(const InstanceData& instance) {
  if ((instance.kind >> groundShift) != 0) return true;
  return instance.image == 0 && instance.opacity >= 1 && (instance.kind & softEdge) == 0;
}

}  // namespace

Result<void> addRays(Assets& assets, FrameInput& input) {
  RayInput rays;
  std::vector<Waiting> waiting;
  const Vec3 eye{input.frame.eye[0], input.frame.eye[1], input.frame.eye[2]};
  const auto place = [&](const Batch& batch, std::uint32_t instance, const Level& level) {
    const InstanceData& data = input.instances.at(instance);
    rays.placed.push_back({.rows = data.rows,
                           .number = static_cast<std::uint32_t>(rays.parts.size()),
                           .solid = isSolid(data),
                           .shape = {}});
    rays.parts.push_back({.vertices = batch.vertices,
                          .indices = batch.indices,
                          .first = level.first,
                          .instance = instance,
                          .own = batch.game != nullptr,
                          .posed = {}});
  };
  for (std::uint32_t b = 0; b < input.batches.size(); ++b) {
    const Batch& batch = input.batches[b];
    if (batch.holds) {
      for (std::uint32_t i = batch.first; i < batch.first + batch.count; ++i)
        waiting.push_back({.away = length(input.balls.at(i).at - eye), .batch = b, .instance = i});
      continue;
    }
    const auto raised = assets.raised(batch.model, batch.part);
    if (!raised) return std::unexpected(raised.error());
    for (std::uint32_t i = batch.first; i < batch.first + batch.count; ++i) {
      place(batch, i, raised->level);
      rays.placed.back().shape = raised->solid;
    }
  }
  std::ranges::stable_sort(waiting, {}, &Waiting::away);
  std::uint32_t triangles = 0;
  for (const Waiting& one : waiting) {
    const Batch& batch = input.batches[one.batch];
    const Level& level = levelWithin(batch.levels, mostEach);
    const std::uint32_t rows = (batch.corners + posedAcross - 1) / posedAcross;
    if (triangles + (level.count / 3) > mostPosed || rays.rows + rows > mostRows) break;
    triangles += level.count / 3;
    place(batch, one.instance, level);
    rays.placed.back().shaped = rays.parts.back().posed = static_cast<std::uint32_t>(rays.posed.size());
    rays.posed.push_back({.batch = one.batch, .instance = one.instance, .row = rays.rows, .level = level});
    rays.rows += rows;
  }
  if (!rays.placed.empty()) input.rays = std::move(rays);
  return {};
}

}  // namespace adam
