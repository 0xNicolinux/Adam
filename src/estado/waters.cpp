#include "estado/waters.hpp"

#include <algorithm>
#include <expected>
#include <optional>
#include <utility>
#include <vector>

#include "base/error.hpp"
#include "estado/pool.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"
#include "estado/wave.hpp"
#include "estado/world.hpp"

namespace adam {

Result<Waters> Waters::read(const World& world, const WaveShape* shape) {
  Waters waters;
  if (const auto pool = world.schema().component("pool")) {
    std::vector<EntityId> found;
    world.each(world.schema().withNeeds(*pool), found);
    waters.basins_.reserve(found.size());
    for (const EntityId id : found) waters.basins_.emplace_back(world, id);
  }
  if (shape != nullptr) {
    auto sea = readSea(world, *shape);
    if (!sea) return std::unexpected(std::move(sea).error());
    waters.sea_ = *std::move(sea);
  }
  return waters;
}

WaterPoint Waters::atSea(Vec3 point, std::optional<double>* hint) const {
  const double z = sea_.front().toSea(point).z;
  const auto mine = std::ranges::find_if(sea_, [z](const Wave& wave) { return z >= wave.low; });
  const Wave& wave = mine != sea_.end() ? *mine : sea_.back();
  const double u = waveNear(wave, point, hint != nullptr ? *hint : std::nullopt);
  if (hint != nullptr) *hint = u;
  const double x = wave.toSea(point).x;
  const WavePoint skin = wavePoint(wave, u, x);
  // A superfície anda com a onda e muda com a idade; a água acompanha só o que a empurra para fora.
  const WaveShape::Sample s = wave.shape->sample(u, wave.ageAt(x), wave.size);
  const Vec3 moves = wave.toWorld({0, static_cast<float>(wave.aging * s.heightByAge),
                                   static_cast<float>(wave.travel + (wave.aging * s.acrossByAge))});
  const Vec3 lifts{0, static_cast<float>(wave.swells.at(point.x, point.z).speed), 0};
  return {.depth = dot(skin.at - point, skin.normal),
          .normal = skin.normal,
          .speed = skin.normal * dot(moves + lifts, skin.normal)};
}

std::optional<WaterPoint> Waters::at(Vec3 point, std::optional<double>* hint) const {
  std::optional<WaterPoint> best;
  if (!sea_.empty()) best = atSea(point, hint);
  for (const Basin& basin : basins_) {
    const auto here = basin.at(point);
    if (here && (!best || here->depth > best->depth)) best = here;
  }
  return best;
}

}  // namespace adam
