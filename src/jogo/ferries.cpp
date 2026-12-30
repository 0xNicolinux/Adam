#include "jogo/ferries.hpp"

#include <algorithm>
#include <cmath>
#include <expected>
#include <string_view>
#include <vector>

#include "base/error.hpp"
#include "estado/columns.hpp"
#include "estado/probe.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"
#include "estado/world.hpp"

namespace adam {
namespace {

constexpr float stepTime = 1.0F / 60;
constexpr float docked = 0.005F;

// Sai e chega devagar: leva meio segundo para pegar a velocidade toda.
float paceAt(float full, float done, float left) {
  const auto by = [&](float far) { return std::sqrt(4 * full * std::max(far, 0.0F)) + 0.05F; };
  return std::min({full, by(done), by(left), left / stepTime});
}

void sail(EntityFields& own) {
  const Vec3 at = own.vector("at");
  if (!own.get<bool>("ferrySet")) {
    own.set("ferrySet", true);
    own.set("ferryHome", at);
    own.set("ferryBack", true);  // começa parada na primeira ponta
  }
  const bool back = own.get<bool>("ferryBack");
  const Vec3 home = own.vector("ferryHome");
  const Vec3 away = own.vector("ferryTo");
  const Vec3 goal = back ? home : away;
  const Vec3 left = goal - at;
  const float far = length(left);
  Vec3 speed;
  if (far > docked) {
    const float full = std::max(static_cast<float>(own.number("ferrySpeed")), 0.0F);
    own.set("ferryRested", 0.0);
    if (own.get<bool>("ferryGoing"))
      speed = normalized(left) * paceAt(full, length(at - (back ? away : home)), far);
  } else {
    const double rested = own.number("ferryRested") + static_cast<double>(stepTime);
    own.set("ferryRested", rested);
    if (rested >= own.number("ferryRest") && own.get<bool>("ferryGoing")) {
      own.set("ferryBack", !back);
      own.set("ferryRested", 0.0);
    }
  }
  own.set("speed", speed);
}

}  // namespace

Result<std::vector<Crossing>> stepFerries(World& world) {
  std::vector<EntityId> list;
  world.each(World::bit(engineComponent(world, "ferry")) | World::bit(engineComponent(world, "body")), list);
  std::vector<Crossing> out;
  for (const EntityId id : list) {
    EntityFields own(world, id);
    if (own.text("kind") != "moved")
      return std::unexpected(Error{"ferry pede um corpo com kind = \"moved\""});
    sail(own);
    // Quem planeja só conta com um chão plano e que está andando.
    const std::string_view shape = own.text("shape");
    if ((shape != "box" && shape != "cylinder") || !own.get<bool>("ferryGoing")) continue;
    Vec3 size = own.vector("size");
    if (shape == "cylinder") size.z = size.x;
    const Vec3 top{0, size.y / 2, 0};
    out.push_back({.ferry = id,
                   .from = own.vector("ferryHome") + top,
                   .to = own.vector("ferryTo") + top,
                   .size = size,
                   .speed = std::max(static_cast<float>(own.number("ferrySpeed")), 0.1F),
                   .rest = static_cast<float>(own.number("ferryRest"))});
  }
  return out;
}

}  // namespace adam
