#include "render/pools.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

#include "base/math.hpp"
#include "estado/pool.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"
#include "render/cull.hpp"
#include "render/curve.hpp"
#include "render/frame_data.hpp"
#include "render/scene.hpp"

namespace adam {
namespace {

// Um anel some depois disto, em segundos.
constexpr double fading = 5;

void addRings(const Scene& scene, const Pool& pool, PoolInput& out) {
  for (const Ripple& ripple : scene.ripples) {
    const double age = scene.seconds - ripple.from;
    if (age < 0 || age > fading || ripple.height <= 0) continue;
    const Vec3 path = ripple.at - pool.at;
    const float x = dot(path, pool.right);
    const float z = dot(path, pool.forward);
    const float reach = 1 + (static_cast<float>(age) * 1.5F);
    if (std::abs(x) > pool.half.x + reach || std::abs(z) > pool.half.z + reach) continue;
    if (std::abs(dot(path, pool.up)) > pool.half.y + 1) continue;
    out.rings.push_back({.x = x, .z = z, .age = static_cast<float>(age), .height = ripple.height});
    out.data.ringReach += ripple.height;
  }
}

PoolData dataOf(const Pool& pool, float time) {
  PoolData out{.at = pool.at,
               .clear = pool.clear,
               .right = pool.right,
               .waves = pool.waves,
               .up = pool.up,
               .waveSize = pool.waveSize,
               .forward = pool.forward,
               .foam = pool.foam,
               .half = pool.half,
               .color = pool.color,
               .time = time,
               .wind = {dot(pool.wind, pool.right), dot(pool.wind, pool.forward)},
               .flow = {dot(pool.flow, pool.right), dot(pool.flow, pool.forward)}};
  const bool still = out.wind[0] == 0 && out.wind[1] == 0;
  const double base = still ? 0 : atan2(out.wind[1], out.wind[0]);
  for (std::size_t i = 0; i < poolWaves.size(); ++i) {
    const PoolWave& kind = poolWaves.at(i);
    // Sem vento, cada uma vai para um lado, e a água só balança. Igual em estado/pool.cpp.
    const double angle = base + (still ? static_cast<double>(i) * 2.399963 : kind.aside);
    const double k = 6.283185307179586 / (kind.size * pool.waveSize);
    const double turn = kind.phase - (std::sqrt(9.81 * k) * static_cast<double>(time));
    out.kinds.at(i) = {static_cast<float>(cos(angle) * k), static_cast<float>(sin(angle) * k),
                       static_cast<float>(std::fmod(turn, 6.283185307179586)),
                       static_cast<float>(kind.height) * pool.waves};
  }
  return out;
}

// As que devolvem luz valem mesmo fora da vista: o teto que elas acendem pode estar nela.
void addPonds(const Scene& scene, FrameInput& input) {
  constexpr std::size_t most = 7;
  constexpr float far = 60;
  std::vector<std::pair<float, PoolData>> found;
  for (const Pool& pool : scene.pools) {
    const float away = length(pool.at - scene.view.toward) - length(pool.half);
    if (away < far) found.emplace_back(away, dataOf(pool, input.frame.time));
  }
  std::ranges::stable_sort(found, {}, &std::pair<float, PoolData>::first);
  for (const auto& [away, data] : found) {
    if (input.ponds.size() < most) input.ponds.push_back(data);
  }
}

}  // namespace

void addPools(const Scene& scene, FrameInput& input) {
  const Sight sight(input.frame.clip);
  const Curve curve = curveOf(input.frame);
  const Vec3 ahead = normalized(scene.view.toward - scene.view.eye);
  std::vector<std::pair<float, PoolInput>> found;
  for (const Pool& pool : scene.pools) {
    const Vec3 middle = pool.at - pool.up * (pool.half.y / 2);
    if (!sight.sees(curve.rounded(Ball{.at = middle, .radius = length(pool.half) + pool.waves}))) continue;
    PoolInput one{.data = dataOf(pool, input.frame.time), .rings = {}};
    addRings(scene, pool, one);
    one.data.ringCount = static_cast<std::uint32_t>(one.rings.size());
    // As alturas das ondas somam 1 (poolWaves, em estado/pool.hpp).
    one.data.top = pool.waves + one.data.ringReach + 0.001F;
    found.emplace_back(dot(middle - scene.view.eye, ahead), std::move(one));
  }
  std::ranges::stable_sort(found, std::ranges::greater{}, &std::pair<float, PoolInput>::first);
  for (auto& [away, pool] : found) input.pools.push_back(std::move(pool));
  addPonds(scene, input);
}

}  // namespace adam
