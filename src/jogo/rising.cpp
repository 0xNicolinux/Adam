#include "jogo/rising.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <expected>
#include <numbers>
#include <optional>
#include <span>
#include <vector>

#include "animacao/pose.hpp"
#include "base/error.hpp"
#include "base/math.hpp"
#include "estado/columns.hpp"
#include "estado/model.hpp"
#include "estado/moves.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"
#include "estado/world.hpp"
#include "jogo/actors.hpp"
#include "jogo/limbs.hpp"

namespace adam {
namespace {

// O mais baixo que a dobra fica do chão: a grossura do membro.
constexpr float knee = 0.075F;
constexpr float elbow = 0.055F;

// De 0 a 1 entre dois momentos, sem tranco nas pontas.
float ease(float t, float from, float to) {
  const float x = std::clamp((t - from) / (to - from), 0.0F, 1.0F);
  return x * x * (3 - (2 * x));
}

// Vai de 0 a 1 e volta a 0.
float bump(float t, float from, float to) {
  const float middle = (from + to) / 2;
  return ease(t, from, middle) * (1 - ease(t, middle, to));
}

Placed mixed(const Placed& from, const Placed& to, float turn, Vec3 at) {
  return {.turn = mix(from.turn, to.turn, turn),
          .at = {from.at.x + ((to.at.x - from.at.x) * at.x), from.at.y + ((to.at.y - from.at.y) * at.y),
                 from.at.z + ((to.at.z - from.at.z) * at.z)}};
}

Placed sideways(Placed placed, float off) {
  placed.at.x += off;
  return placed;
}

// As pontas dos membros que caem dobrando: os pés, que pisam, e as mãos.
struct Tip {
  std::size_t joint = 0, top = 0;
  bool foot = false;
};

std::vector<Tip> tipsOf(const ModelFile& model, const Moves& moves) {
  std::vector<Tip> out;
  for (std::size_t i = 0; i < model.joints.size(); ++i) {
    const bool foot = model.joints[i].planted;
    const bool hand = std::ranges::any_of(moves.limbs, [&](const Limb& limb) {
      return length(limb.hinge) > 0 && limb.tip == model.joints[i].name;
    });
    const auto middle = model.joints[i].parent;
    const auto top = middle ? model.joints[*middle].parent : std::nullopt;
    if ((foot || hand) && top) out.push_back({.joint = i, .top = *top, .foot = foot});
  }
  return out;
}

}  // namespace

Result<std::vector<Placed>> risingPose(const World& world, EntityId id, const Moves& moves,
                                       const ModelFile& model, const Whereabouts& where,
                                       std::span<const Placed> stands) {
  const auto known = fallenPose(world, id, moves, model, where);
  if (!known) return std::unexpected(known.error());
  const std::vector<Placed>& fallen = *known;
  const auto hips = jointIn(model, moves.limbs.front().bone);
  if (!hips) return std::unexpected(hips.error());
  const EntityView own(world, id);
  const float t = 1 - static_cast<float>(own.number("actorRise"));
  const auto gesture = static_cast<int>(own.number("actorGesture"));
  const float lead = gesture % 2 == 0 ? 1 : -1;  // de que lado vai o pé que pisa primeiro
  const bool leans = gesture >= 2;               // uma das mãos se apoia no joelho, em vez de no chão

  const std::vector<Placed> from = inParent(model, fallen);
  const std::vector<Placed> to = inParent(model, stands);
  std::vector<Placed> local(from.size());
  const float body = ease(t, 0.1F, 0.95F);
  for (std::size_t i = 0; i < local.size(); ++i) local[i] = mixed(from[i], to[i], body, {body, body, body});
  // O quadril vai para cima dos pés ainda baixo, e sobe por último.
  const float across = ease(t, 0, 0.6F);
  const Placed low = sideways(
      mixed(fallen[*hips], stands[*hips], ease(t, 0.05F, 0.75F), {across, ease(t, 0.3F, 0.95F), across}),
      lead * bump(t, 0.2F, 0.9F) * 0.07F);
  const auto above = model.joints[*hips].parent;
  const std::vector<Placed> placed = inModel(model, local);
  local[*hips] = above ? Placed{.turn = inverse(placed[*above].turn) * low.turn,
                                .at = inverse(placed[*above].turn) * (low.at - placed[*above].at)}
                       : low;
  const std::vector<Tip> tips = tipsOf(model, moves);
  const auto leads = [&](const Tip& tip) { return stands[tip.joint].at.x * lead > 0; };
  const auto front = std::ranges::find_if(tips, [&](const Tip& tip) { return tip.foot && leads(tip); });
  for (const Tip& tip : tips) {
    const std::vector<Placed> now = inModel(model, local);
    const Placed& start = fallen[tip.joint];
    const Placed& end = stands[tip.joint];
    if (tip.foot) {
      // Um pé de cada vez: ele passa por um joelho no chão.
      const float starts = leads(tip) ? 0 : 0.28F;
      const float moved = ease(t, starts, starts + 0.4F);
      Placed goal = mixed(start, end, moved, {moved, moved, moved});
      goal.at.y += bump(t, starts, starts + 0.4F) * 0.07F;
      // Longe demais para a perna, o pé fica onde ela alcança, sem entrar no chão.
      reachFor(model, local, tip.joint, goal);
      liftBend(model, local, tip.joint, knee);
      continue;
    }
    const Vec3 rest = now[tip.joint].at;
    if (leans && leads(tip) && front != tips.end()) {
      // Empurra o joelho do pé que já pisou.
      const std::size_t bent = model.joints[front->joint].parent.value_or(front->joint);
      const Vec3 on = now[bent].at + Vec3{0, 0.07F, 0.02F};
      reachFor(model, local, tip.joint,
               {.turn = now[tip.joint].turn, .at = rest + (on - rest) * bump(t, 0.25F, 1)});
      continue;
    }
    // A mão se apoia ao lado do ombro enquanto o corpo está baixo. A do pé de trás demora mais a soltar.
    const float push = bump(t, 0, leads(tip) ? 0.65F : 0.85F);
    const Vec3 side = now[tip.top].at - now[*hips].at;
    const Vec3 ground{now[tip.top].at.x + (side.x * 0.2F), 0.03F, now[tip.top].at.z + (side.z * 0.2F)};
    reachFor(model, local, tip.joint, {.turn = now[tip.joint].turn, .at = rest + (ground - rest) * push});
    liftBend(model, local, tip.joint, elbow);
  }
  return inModel(model, local);
}

double yawToRise(const ModelFile& model, const Moves& moves, std::span<const Placed> fallen, double yaw) {
  const auto hips = jointIn(model, moves.limbs.front().bone);
  if (!hips) return yaw;
  // Em repouso, o modelo olha para +z, com a cabeça para +y.
  std::vector<Placed> rests;
  rests.reserve(model.joints.size());
  for (const Joint& joint : model.joints) rests.push_back(joint.rest);
  const Quat turned = fallen[*hips].turn * inverse(inModel(model, rests)[*hips].turn);
  const Vec3 up = turned * Vec3{0, 1, 0};
  const Vec3 ahead = turned * Vec3{0, 0, 1};
  Vec3 way = ahead.y > 0 ? up * -1 : up;
  way.y = 0;
  // Quase de pé, ou sentado, ele já olha para algum lado.
  if (length(way) < 0.4F) way = {ahead.x, 0, ahead.z};
  return length(way) < 0.1F ? yaw : std::remainder(yaw + atan2(way.x, way.z), 2 * std::numbers::pi);
}

}  // namespace adam
