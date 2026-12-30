#include "jogo/footing.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <expected>
#include <vector>

#include "animacao/pose.hpp"
#include "base/error.hpp"
#include "estado/columns.hpp"
#include "estado/model.hpp"
#include "estado/probe.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"
#include "estado/world.hpp"
#include "jogo/actors.hpp"

namespace adam {
namespace {

constexpr float stepTime = 1.0F / 60;
constexpr float flattest = 0.6F;  // o chão mais íngreme em que um pé se deita

constexpr float toeReach = 0.13F;  // do tornozelo à ponta, em metros

float share(float lag) { return stepTime / (lag + stepTime); }

// Quanto o chão sobe por metro nesta direção.
float slopeOf(Vec3 normal, Vec3 way) { return -((normal.x * way.x) + (normal.z * way.z)) / normal.y; }

}  // namespace

Result<void> Footholds::step(const World& world, EntityId id, Probe& probe, const ModelFile& model,
                             const Whereabouts& where, std::vector<Placed>& placed) {
  const EntityView own(world, id);
  const bool fresh = !height_;
  const float plane = where.placed.at.y;
  const bool grounded = own.get<bool>("grounded");
  const auto stepUp = static_cast<float>(own.number("stepUp"));
  const Vec3 slope = own.vector("groundNormal");
  share_ = fresh ? (grounded ? 1.0F : 0.0F) : share_ + (((grounded ? 1.0F : 0.0F) - share_) * share(0.04F));

  // Em uma ladeira o plano sobe com ele; o que passa disso é um degrau, e o corpo o sobe aos poucos.
  float height = height_.value_or(plane);
  if (grounded && slope.y > flattest) {
    const Vec3 speed = own.vector("speed");
    height -= ((speed.x * slope.x) + (speed.z * slope.z)) / slope.y * stepTime;
  }
  const bool leaps = !grounded || std::abs(plane - height) > (stepUp * 1.6F) + 0.05F;
  height = leaps ? plane : height + ((plane - height) * share(0.07F));
  height_ = height;

  std::vector<std::size_t> tips;
  for (std::size_t i = 0; i < model.joints.size(); ++i) {
    if (model.joints[i].planted) tips.push_back(i);
  }
  if (tips.empty()) return {};
  feet_.resize(tips.size());
  const float reach = stepUp + 0.15F;
  const Vec3 ahead = where.placed.turn * Vec3{0, 0, 1};
  std::vector<Sole> soles;
  float lowest = 0;
  for (std::size_t i = 0; i < tips.size(); ++i) {
    const Vec3 foot = where.placed.at + where.placed.turn * (placed[tips[i]].at * where.size);
    float lift = 0;
    Vec3 normal{0, 1, 0};
    // Embaixo do calcanhar e da ponta: vale o mais alto, para ela não entrar no degrau seguinte.
    bool found = false;
    for (const float along : {0.0F, toeReach * where.size}) {
      if (!grounded) break;
      const Vec3 at = foot + ahead * along;
      const auto floor = probe.first({.from = {at.x, plane + reach, at.z},
                                      .to = {at.x, plane - reach, at.z},
                                      .choice = {.skip = id, .groups = {}}});
      if (!floor) return std::unexpected(floor.error());
      if (!*floor || (*floor)->normal.y <= flattest) continue;
      const float rise = (*floor)->at.y - plane;
      if (!found) normal = (*floor)->normal;
      lift = found ? std::max(lift, rise - (toeReach * where.size * slopeOf(normal, ahead))) : rise;
      found = true;
    }
    Foot& held = feet_[i];
    const float part = fresh ? 1 : share(0.05F);
    held.lift += (lift - held.lift) * part;
    held.normal = normalized(held.normal + (normal - held.normal) * part);
    const Vec3 inside = inverse(where.placed.turn) * held.normal;
    soles.push_back({.tip = tips[i],
                     .lift = held.lift * share_ / where.size,
                     .tilt = mix({}, between({0, 1, 0}, inside), share_)});
    lowest = std::min(lowest, held.lift);
  }
  // Ele se abaixa para o pé de baixo alcançar, mas não tanto que fique de cócoras.
  const float sink = (height - plane) + (std::max(lowest, -reach) * share_ * 0.9F);
  const bool level =
      std::abs(sink) < 1e-4F &&
      std::ranges::all_of(
          soles, [](const Sole& sole) { return std::abs(sole.lift) < 1e-4F && sole.tilt.w > 0.99999F; });
  if (!level) placed = settleFeet(model, placed, sink / where.size, soles);
  return {};
}

}  // namespace adam
