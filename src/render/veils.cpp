#include "render/veils.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <expected>
#include <format>
#include <functional>
#include <span>
#include <string>
#include <vector>

#include "base/error.hpp"
#include "estado/schema.hpp"
#include "estado/spark.hpp"
#include "gpu/types.hpp"
#include "render/cull.hpp"
#include "render/curve.hpp"
#include "render/frame_data.hpp"
#include "render/matrix.hpp"
#include "render/scene.hpp"

namespace adam {
namespace {

constexpr double mostParticles = 200'000;

float larger(Vec3 v) { return std::max({std::abs(v.x), std::abs(v.y), std::abs(v.z)}); }

// Uma esfera que contém todas as partículas vivas.
Ball ballOf(const EmitterData& e, std::span<const SparkFlight> flights) {
  const float life = e.lifetime;
  const float far = ((length(e.launch) + length(e.scatter) + length(e.drift)) * life) +
                    (std::abs(e.pull) * life * life / 2) + (length(e.area) / 2);
  float bounced = 0;
  for (const SparkFlight& flight : flights) bounced = std::max(bounced, length(flight.back().at - e.at));
  return {.at = e.at, .radius = far + bounced + std::max(e.sizeStart, e.sizeEnd)};
}

}  // namespace

Result<void> sortVeils(const Scene& scene,
                       const std::function<Result<TextureId>(const std::string&)>& texture,
                       const Slack& slack, FrameInput& input) {
  const Sight sight(input.frame.clip);
  const Curve curve = curveOf(input.frame);
  const Vec3 ahead = normalized(scene.view.toward - scene.view.eye);
  const auto away = [&](Vec3 at) { return dot(at - scene.view.eye, ahead); };
  for (std::uint32_t b = 0; b < input.batches.size(); ++b) {
    const Batch& batch = input.batches[b];
    if (!batch.veiled) continue;
    for (std::uint32_t i = batch.first; i < batch.first + batch.count; ++i) {
      const Ball& ball = input.balls[i];
      if (!sight.sees(ball)) continue;
      const auto first = static_cast<std::uint32_t>(input.order.size());
      input.order.push_back(i);
      input.veils.push_back(
          {.away = away(ball.at),
           .object = Drawing{.batch = b, .first = first, .count = 1, .level = levelFor(batch, ball, slack)},
           .emitter = 0,
           .count = 0,
           .at = ball.at,
           .coarse = (input.instances[i].kind & coarse) != 0});
    }
  }
  for (const Emitter& emitter : scene.emitters) {
    const double clock = scene.seconds - emitter.from;
    EmitterData data = emitter.data;
    if (clock < 0 || data.rate <= 0 || data.lifetime <= 0) continue;
    const double count = std::ceil(static_cast<double>(data.rate) * data.lifetime) + 1;
    if (count > mostParticles) {
      return std::unexpected(
          Error{std::format("emissor com {:.0f} partículas vivas (emitRate × lifetime); o máximo é {:.0f}",
                            count, mostParticles)});
    }
    const double newest = std::floor(clock * data.rate);
    data.newest = static_cast<std::int32_t>(std::min(newest, 2e9));
    data.phase = static_cast<float>(clock - (newest / data.rate));
    const double end = emitter.until > 0 ? (emitter.until - emitter.from) * data.rate : 2e9;
    data.last = static_cast<std::int32_t>(std::clamp(std::ceil(end) - 1, -1.0, 2e9));
    // Todas as que nasceram já sumiram.
    if (static_cast<double>(data.newest) - count > data.last) continue;
    const Ball ball = curve.rounded(ballOf(data, emitter.flights));
    // Quem está fora da vista ainda pode fazer sombra nela.
    const bool shades = data.density * (1 - data.additive) > 0.02F;
    const auto index = static_cast<std::uint32_t>(input.emitters.size());
    std::vector<ShadowView*> views;
    if (shades) {
      for (ShadowView& view : input.views) {
        if (!view.kept && Sight(view.data.matrix).sees(ball)) views.push_back(&view);
      }
    }
    const bool seen = sight.sees(ball);
    if (!seen && views.empty()) continue;
    for (ShadowView* view : views) view->sparks.push_back(index);
    const auto image = texture(emitter.image);
    if (!image) return std::unexpected(image.error());
    data.image = image->index;
    data.seed = emitter.id.slot;
    data.slots = static_cast<std::uint32_t>(emitter.flights.size());
    const auto alive = static_cast<std::uint32_t>(count);
    input.emitters.push_back(data);
    input.showers.push_back({.count = alive, .ball = ball, .flights = emitter.flights});
    if (!seen) continue;
    input.veils.push_back({.away = away(data.at) - (larger(data.area) / 2),
                           .object = {},
                           .emitter = index,
                           .count = alive,
                           .at = curve.rounded(data.at)});
  }
  std::ranges::stable_sort(input.veils, std::ranges::greater{}, &Veil::away);
  return {};
}

}  // namespace adam
