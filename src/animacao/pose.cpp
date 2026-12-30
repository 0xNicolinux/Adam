#include "animacao/pose.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "base/math.hpp"
#include "estado/model.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"

namespace adam {
namespace {

// Soma de lugares com pesos. Os giros são levados para o mesmo lado antes: q e -q são o mesmo giro.
struct Mean {
  Quat turn{0, 0, 0, 0};
  Vec3 at;
  float weight = 0;

  void add(const Placed& p, float w) {
    const float same = (turn.x * p.turn.x) + (turn.y * p.turn.y) + (turn.z * p.turn.z) + (turn.w * p.turn.w);
    const float s = same < 0 ? -w : w;
    turn = {turn.x + (p.turn.x * s), turn.y + (p.turn.y * s), turn.z + (p.turn.z * s),
            turn.w + (p.turn.w * s)};
    at = at + p.at * w;
    weight += w;
  }
  [[nodiscard]] Placed get() const { return {.turn = normalized(turn), .at = at * (1 / weight)}; }
};

// Separa um giro no que torce em volta de axis e no que o entorta: q = swing * twist.
Quat twistOf(Quat q, Vec3 axis) {
  const float along = dot({q.x, q.y, q.z}, axis);
  return normalized(Quat{axis.x * along, axis.y * along, axis.z * along, q.w});
}

// O ângulo de um cosseno, igual em qualquer sistema: a pose também decide de onde um corpo cai.
float arc(float cosine) { return static_cast<float>(adam::acos(std::clamp(cosine, -1.0F, 1.0F))); }

float angleAt(Vec3 corner, Vec3 a, Vec3 b) {
  return arc(dot(normalized(a - corner), normalized(b - corner)));
}

// O osso deixa de apontar para onde estava e gira, no modelo, por turn.
void turnInModel(std::vector<Placed>& local, const std::vector<Placed>& placed, const ModelFile& model,
                 std::size_t joint, Quat turn) {
  const auto parent = model.joints[joint].parent;
  const Quat above = parent ? placed[*parent].turn : Quat{};
  local[joint].turn = normalized(inverse(above) * turn * placed[joint].turn);
}

// Gira um filho da raiz em volta da origem do modelo.
void leanOver(const Placed& root, Placed& child, Quat lean) {
  const Placed inside = root * child;
  const Placed leaned{.turn = lean * inside.turn, .at = lean * inside.at};
  const Quat back = inverse(root.turn);
  child = {.turn = normalized(back * leaned.turn), .at = back * (leaned.at - root.at)};
}

Quat restTurn(const ModelFile& model, std::size_t joint) {
  Quat turn = model.joints[joint].rest.turn;
  for (auto up = model.joints[joint].parent; up; up = model.joints[*up].parent) {
    turn = model.joints[*up].rest.turn * turn;
  }
  return turn;
}

// Um movimento que só vale de um osso para cima.
void coverAbove(const ModelFile& model, const Layer& layer, std::vector<Placed>& local) {
  if (!layer.above || !(layer.weight > 0)) return;
  const std::vector<Placed> own = sampleClip(*layer.clip, layer.moment, layer.loops);
  const float share = std::min(layer.weight, 1.0F);
  std::vector<bool> inside(local.size());
  // Os pais vêm sempre antes dos filhos.
  for (std::size_t i = 0; i < local.size(); ++i) {
    const auto parent = model.joints[i].parent;
    inside[i] = i == *layer.above || (parent && inside[*parent]);
    if (inside[i]) {
      local[i] = {.turn = mix(local[i].turn, own[i].turn, share),
                  .at = local[i].at + (own[i].at - local[i].at) * share};
    }
  }
}

// O pescoço e a cabeça repartem o que falta para olhar o ponto. Em repouso, o rosto olha para +z.
void lookAtGaze(const ModelFile& model, std::vector<Placed>& local, const Posture& posture) {
  if (!(posture.heed > 0)) return;
  std::size_t head = local.size();
  for (std::size_t i = 0; i < local.size(); ++i) {
    if (model.joints[i].gaze > 0) head = i;
  }
  if (head == local.size()) return;
  const Vec3 still = inverse(restTurn(model, head)) * Vec3{0, 0, 1};
  const Vec3 posed = inModel(model, local)[head].turn * still;
  for (std::size_t i = 0; i <= head; ++i) {
    const float share = model.joints[i].gaze;
    if (!(share > 0)) continue;
    const std::vector<Placed> placed = inModel(model, local);
    // O limite é da soma dos ossos, contada a partir da pose.
    const Quat whole = between(posed, posture.gaze - placed[head].at);
    const float angle = 2 * arc(std::abs(whole.w));
    const Vec3 allowed = mix({}, whole, angle > widestGaze ? widestGaze / angle : 1) * posed;
    const Quat rest = between(placed[head].turn * still, allowed);
    turnInModel(local, placed, model, i, mix({}, rest, share * std::min(posture.heed, 1.0F)));
  }
}

// O osso em que as duas juntas acima de um pé se prendem: o quadril.
std::optional<std::size_t> hipsAbove(const ModelFile& model, std::size_t tip) {
  auto up = std::optional(tip);
  for (int i = 0; i < 3 && up; ++i) up = model.joints[*up].parent;
  return up;
}

constexpr float hipShare = 0.35F;
constexpr float toeShare = 0.5F;

// O passo cruzado: cada pé vai para onde ele anda, e o de trás passa pela frente do outro. O quadril e as
// pontas dos pés se viram só em parte, e o tronco desfaz a do quadril.
void slantLegs(const ModelFile& model, std::vector<Placed>& local, float slant) {
  if (slant == 0) return;
  const Quat whole = around({0, 1, 0}, slant);
  const Quat turned = around({0, 1, 0}, slant * hipShare);
  const Quat legs = around({0, 1, 0}, slant * (toeShare - hipShare));
  const Quat toes = around({0, 1, 0}, slant * toeShare);
  std::vector<Placed> placed = inModel(model, local);
  std::vector<std::pair<std::size_t, Placed>> goals;
  std::vector<std::size_t> tops;
  std::optional<std::size_t> hips;
  for (std::size_t i = 0; i < local.size(); ++i) {
    const auto above = model.joints[i].planted ? hipsAbove(model, i) : std::nullopt;
    const auto knee = model.joints[i].parent;
    const auto top = knee ? model.joints[*knee].parent : std::nullopt;
    if (!above || !top || (hips && *hips != *above)) continue;
    hips = above;
    goals.emplace_back(i, Placed{.turn = toes * placed[i].turn, .at = whole * placed[i].at});
    tops.push_back(*top);
  }
  if (!hips) return;
  turnInModel(local, placed, model, *hips, turned);
  placed = inModel(model, local);
  for (std::size_t i = 0; i < local.size(); ++i) {
    if (model.joints[i].parent != hips || model.joints[i].helper) continue;
    turnInModel(local, placed, model, i, std::ranges::contains(tops, i) ? legs : inverse(turned));
  }
  for (const auto& [tip, goal] : goals) reachFor(model, local, tip, goal);
}

}  // namespace

std::vector<Placed> sampleClip(const Clip& clip, double moment, bool loops) {
  const std::size_t width = clip.keys.size() / clip.frames;
  const auto last = static_cast<double>(clip.frames - 1);
  double frame = moment * Clip::rate;
  if (loops && last > 0) frame -= std::floor(frame / last) * last;
  frame = std::isfinite(frame) ? std::clamp(frame, 0.0, last) : 0;
  const auto a = static_cast<std::size_t>(frame);
  const std::size_t b = std::min(a + 1, clip.frames - 1);
  const auto part = static_cast<float>(frame - static_cast<double>(a));
  std::vector<Placed> out(width);
  for (std::size_t i = 0; i < width; ++i) {
    const Placed& from = clip.keys[(a * width) + i];
    const Placed& to = clip.keys[(b * width) + i];
    out[i] = {.turn = mix(from.turn, to.turn, part), .at = from.at + (to.at - from.at) * part};
  }
  return out;
}

std::vector<Placed> inModel(const ModelFile& model, std::span<const Placed> local) {
  std::vector<Placed> out(local.begin(), local.end());
  for (std::size_t i = 0; i < out.size(); ++i) {
    if (const auto parent = model.joints[i].parent) out[i] = out[*parent] * local[i];
  }
  return out;
}

std::vector<Placed> inParent(const ModelFile& model, std::span<const Placed> placed) {
  std::vector<Placed> out(placed.begin(), placed.end());
  for (std::size_t i = 0; i < out.size(); ++i) {
    const auto parent = model.joints[i].parent;
    if (!parent) continue;
    const Quat back = inverse(placed[*parent].turn);
    out[i] = {.turn = normalized(back * placed[i].turn), .at = back * (placed[i].at - placed[*parent].at)};
  }
  return out;
}

std::vector<Placed> settleFeet(const ModelFile& model, std::span<const Placed> placed, float sink,
                               std::span<const Sole> soles) {
  std::vector<Placed> lowered(placed.begin(), placed.end());
  for (Placed& one : lowered) one.at.y += sink;
  std::vector<Placed> local = inParent(model, lowered);
  for (const Sole& sole : soles) {
    const Placed& foot = placed[sole.tip];
    reachFor(model, local, sole.tip, {.turn = sole.tilt * foot.turn, .at = foot.at + Vec3{0, sole.lift, 0}});
  }
  return inModel(model, local);
}

void reachFor(const ModelFile& model, std::vector<Placed>& local, std::size_t tip, const Placed& goal) {
  const std::size_t middle = model.joints[tip].parent.value_or(tip);
  const std::size_t top = model.joints[middle].parent.value_or(middle);
  if (middle == tip || top == middle) return;
  std::vector<Placed> placed = inModel(model, local);
  const Vec3 a = placed[top].at;
  const Vec3 b = placed[middle].at;
  const Vec3 c = placed[tip].at;
  const float upper = length(b - a);
  const float lower = length(c - b);
  // Nunca bem esticado: ali o joelho salta de um lado para o outro.
  const float wanted =
      std::clamp(length(goal.at - a), std::abs(upper - lower) * 1.001F, (upper + lower) * 0.9995F);
  const Vec3 bend = normalized(cross(b - a, c - b));
  if (length(bend) > 0) {
    const float cosine = ((upper * upper) + (lower * lower) - (wanted * wanted)) / (2 * upper * lower);
    const float open = arc(cosine);
    turnInModel(local, placed, model, middle, around(bend, angleAt(b, a, c) - open));
    placed = inModel(model, local);
  }
  turnInModel(local, placed, model, top, between(placed[tip].at - a, goal.at - a));
  placed = inModel(model, local);
  local[tip].turn = normalized(inverse(placed[middle].turn) * goal.turn);
}

void liftBend(const ModelFile& model, std::vector<Placed>& local, std::size_t tip, float low) {
  const std::size_t middle = model.joints[tip].parent.value_or(tip);
  const std::size_t top = model.joints[middle].parent.value_or(middle);
  if (middle == tip || top == middle) return;
  const std::vector<Placed> placed = inModel(model, local);
  const Vec3 a = placed[top].at;
  const Vec3 b = placed[middle].at;
  const Vec3 line = normalized(placed[tip].at - a);
  if (b.y >= low || length(line) == 0) return;
  const Vec3 center = a + line * dot(b - a, line);
  const float far = length(b - center);
  // O alto da volta que a dobra pode dar.
  const Vec3 up = normalized(Vec3{0, 1, 0} - line * line.y);
  if (far < 1e-3F || length(up) == 0) return;
  const Vec3 now = (b - center) * (1 / far);
  const Vec3 side = cross(line, up);
  const float wanted = std::clamp((low - center.y) / (far * up.y), -1.0F, 1.0F);
  if (dot(now, up) >= wanted) return;
  const float aside = std::sqrt(std::max(1 - (wanted * wanted), 0.0F)) * (dot(now, side) < 0 ? -1.0F : 1.0F);
  turnInModel(local, placed, model, top, between(now, up * wanted + side * aside));
  const Placed held = placed[tip];
  local[tip].turn = normalized(inverse(inModel(model, local)[middle].turn) * held.turn);
}

void placeHelpers(const ModelFile& model, std::vector<Placed>& placed) {
  for (std::size_t i = 0; i < placed.size(); ++i) {
    const std::optional<Helper>& helper = model.joints[i].helper;
    if (!helper) {
      const auto parent = model.joints[i].parent;
      if (parent && model.joints[*parent].helper) placed[i] = placed[*parent] * model.joints[i].rest;
      continue;
    }
    // Quanto cada um girou desde o repouso, visto do modelo.
    const Quat from = placed[helper->from].turn * inverse(restTurn(model, helper->from));
    const Quat to = placed[helper->to].turn * inverse(restTurn(model, helper->to));
    const Quat turned = inverse(from) * to;
    // O osso torce em volta do próprio comprimento: y, no Blender.
    const Quat still = restTurn(model, i);
    const Quat twist = twistOf(turned, still * Vec3{0, 1, 0});
    const Quat swing = turned * inverse(twist);
    placed[i].turn = from * mix({}, swing, helper->swing) * mix({}, twist, helper->twist) * still;
  }
}

std::vector<Placed> blendLayers(const ModelFile& model, std::span<const Layer> layers,
                                const Posture& posture) {
  const std::size_t width = model.joints.size();
  std::vector<Mean> sums(width);
  std::vector<Mean> tips(width);
  float whole = 0;
  for (const Layer& layer : layers) {
    if (!(layer.weight > 0) || layer.above) continue;
    const std::vector<Placed> local = sampleClip(*layer.clip, layer.moment, layer.loops);
    const std::vector<Placed> placed = inModel(model, local);
    for (std::size_t i = 0; i < width; ++i) {
      sums[i].add(local[i], layer.weight);
      if (model.joints[i].planted) tips[i].add(placed[i], layer.weight);
    }
    whole += layer.weight;
  }
  std::vector<Placed> local(width);
  for (std::size_t i = 0; i < width; ++i) {
    local[i] = whole > 0 ? sums[i].get() : model.joints[i].rest;
    // Quem deita é o corpo, e não a raiz: ela é o chão em que ele pisa.
    const auto parent = model.joints[i].parent;
    if (parent && !model.joints[*parent].parent) leanOver(local[*parent], local[i], posture.lean);
  }
  for (std::size_t i = 0; i < width && whole > 0; ++i) {
    if (model.joints[i].planted) reachFor(model, local, i, tips[i].get());
  }
  for (const Layer& layer : layers) coverAbove(model, layer, local);
  slantLegs(model, local, posture.slant);
  for (const Reach& reach : posture.reaches) {
    const Placed now = inModel(model, local)[reach.tip];
    const float grip = std::clamp(reach.grip, 0.0F, 1.0F);
    if (grip > 0)
      reachFor(model, local, reach.tip, {.turn = now.turn, .at = now.at + (reach.goal - now.at) * grip});
  }
  lookAtGaze(model, local, posture);
  return inModel(model, local);
}

std::vector<Rows> bonesOf(const ModelFile& model, std::span<const Placed> placed) {
  std::vector<Rows> out;
  out.reserve(placed.size());
  for (std::size_t i = 0; i < placed.size(); ++i) out.push_back(after(rowsOf(placed[i]), model.toJoint[i]));
  return out;
}

}  // namespace adam
