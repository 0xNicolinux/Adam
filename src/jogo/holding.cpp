#include "jogo/holding.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <expected>
#include <optional>
#include <vector>

#include "animacao/pose.hpp"
#include "base/error.hpp"
#include "estado/columns.hpp"
#include "estado/model.hpp"
#include "estado/moves.hpp"
#include "estado/probe.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"
#include "estado/world.hpp"
#include "jogo/actors.hpp"

namespace adam {
namespace {

constexpr float stepTime = 1.0F / 60;
constexpr float palm = 0.035F;  // do punho ao que ela toca

float share(float lag) { return stepTime / (lag + stepTime); }

// O que se pode segurar: nada que caia, ande ou se mova depressa.
bool holds(const World& world, EntityId id) {
  const EntityView body(world, id);
  return body.text("kind") != "dynamic" && !body.has("walker");
}

struct Arm {
  std::size_t tip = 0;
  Vec3 shoulder;
  Vec3 out, ahead;  // para fora do corpo e para a frente dele
  float reach = 0;
};

// O alto de um corrimão, entre a cintura e o peito.
Result<std::optional<Vec3>> railBy(const World& world, EntityId id, Probe& probe, const Arm& arm) {
  constexpr float width = 0.12F;
  const Vec3 above = arm.shoulder + arm.out * (arm.reach * 0.42F) + arm.ahead * (arm.reach * 0.35F);
  const auto rail = probe.first({.from = above - Vec3{0, arm.reach * 0.25F, 0},
                                 .to = above - Vec3{0, arm.reach * 0.95F, 0},
                                 .radius = width * arm.reach / 0.6F,
                                 .choice = {.skip = id, .groups = {}}});
  if (!rail) return std::unexpected(rail.error());
  if (!*rail || (*rail)->distance <= 0 || (*rail)->normal.y < 0.5F || !holds(world, (*rail)->entity))
    return std::nullopt;
  return (*rail)->at + Vec3{0, palm, 0};
}

// A parede ao lado, na altura do peito.
Result<std::optional<Vec3>> wallBy(const World& world, EntityId id, Probe& probe, const Arm& arm) {
  const Vec3 from = arm.shoulder - Vec3{0, arm.reach * 0.3F, 0};
  const Vec3 way = normalized(arm.out + arm.ahead * 0.45F);
  const auto wall = probe.first(
      {.from = from, .to = from + way * (arm.reach * 0.85F), .choice = {.skip = id, .groups = {}}});
  if (!wall) return std::unexpected(wall.error());
  if (!*wall || std::abs((*wall)->normal.y) > 0.3F || dot((*wall)->normal, arm.out) > -0.7F ||
      !holds(world, (*wall)->entity))
    return std::nullopt;
  return (*wall)->at + (*wall)->normal * palm;
}

// Para onde a mão aponta, vista dela mesma: em repouso, continua o antebraço.
Vec3 fingersOf(const ModelFile& model, std::size_t tip) {
  const std::size_t middle = model.joints[tip].parent.value_or(tip);
  std::vector<Placed> rests;
  rests.reserve(model.joints.size());
  for (const Joint& joint : model.joints) rests.push_back(joint.rest);
  const std::vector<Placed> placed = inModel(model, rests);
  return inverse(placed[tip].turn) * normalized(placed[tip].at - placed[middle].at);
}

}  // namespace

Result<void> Handholds::step(const World& world, EntityId id, Probe& probe, const Moves& moves,
                             const ModelFile& model, const Whereabouts& where,
                             const std::vector<std::size_t>& busy, std::vector<Placed>& placed) {
  const EntityView own(world, id);
  const auto wish = static_cast<float>(std::clamp(own.number("actorTouch"), 0.0, 1.0));
  if (wish <= 0) {
    hands_.clear();
    return {};
  }
  const auto pace = static_cast<float>(own.number("actorPace"));
  // Correndo, no ar ou no meio de um golpe, os braços são do movimento.
  const float calm = std::clamp(2.6F - pace, 0.0F, 1.0F) *
                     static_cast<float>((1 - own.number("actorPlay")) * (1 - own.number("actorAir")));
  std::vector<Placed> local;
  std::size_t count = 0;
  for (const Limb& limb : moves.limbs) {
    if (!(length(limb.hinge) > 0) || limb.tip.empty()) continue;
    const auto tip = jointIn(model, limb.tip);
    if (!tip) return std::unexpected(tip.error());
    const auto middle = model.joints[*tip].parent;
    const auto top = middle ? model.joints[*middle].parent : std::nullopt;
    if (model.joints[*tip].planted || !middle || !top) continue;
    if (hands_.size() <= count) hands_.emplace_back();
    Hand& hand = hands_[count++];
    const float side = placed[*top].at.x < 0 ? -1.0F : 1.0F;
    const Arm arm{.tip = *tip,
                  .shoulder = where.placed.at + where.placed.turn * (placed[*top].at * where.size),
                  .out = where.placed.turn * Vec3{side, 0, 0},
                  .ahead = where.placed.turn * Vec3{0, 0, 1},
                  .reach = (length(placed[*tip].at - placed[*middle].at) +
                            length(placed[*middle].at - placed[*top].at)) *
                           where.size};
    std::optional<Vec3> hold;
    Vec3 point{0, -0.1F, 1};  // no corrimão, os dedos vão ao longo dele
    if (calm > 0 && !std::ranges::contains(busy, *tip)) {
      auto found = railBy(world, id, probe, arm);
      // Parado, ninguém fica com a mão na parede.
      if (found && !*found && pace > 0.4F) {
        found = wallBy(world, id, probe, arm);
        point = {0, 0.8F, 0.6F};
      }
      if (!found) return std::unexpected(found.error());
      hold = *found;
    }
    if (hold) {
      const Vec3 inside = where.inside(*hold);
      hand.goal = hand.grip < 0.02F ? inside : hand.goal + (inside - hand.goal) * share(0.06F);
      hand.point = hand.grip < 0.02F ? point : hand.point + (point - hand.point) * share(0.06F);
    }
    hand.grip += ((hold ? calm * wish : 0) - hand.grip) * share(hold ? 0.16F : 0.12F);
    if (hand.grip < 0.01F) continue;
    if (local.empty()) local = inParent(model, placed);
    const Placed& now = placed[*tip];
    const float grip = hand.grip * hand.grip * (3 - (2 * hand.grip));
    const Vec3 fingers = now.turn * fingersOf(model, *tip);
    const Quat turn = mix(now.turn, between(fingers, normalized(hand.point)) * now.turn, grip);
    reachFor(model, local, *tip, {.turn = turn, .at = now.at + (hand.goal - now.at) * grip});
  }
  if (!local.empty()) placed = inModel(model, local);
  return {};
}

}  // namespace adam
