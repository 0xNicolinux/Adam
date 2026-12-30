#include "animacao/strands.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <utility>
#include <vector>

#include "estado/model.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"

namespace adam {
namespace {

constexpr int parts = 8;
constexpr int rounds = 6;
constexpr float slice = 1.0F / 60 / parts;
constexpr float gravity = 9.81F;
constexpr int settling = 45;
constexpr float farthest = 2;  // em metros por passo: além disso é um corte, e não um movimento

Vec3 mix(Vec3 a, Vec3 b, float t) { return a + (b - a) * t; }

Vec3 nearestOn(Vec3 a, Vec3 b, Vec3 p) {
  const Vec3 along = b - a;
  const float size = dot(along, along);
  return size > 0 ? a + along * std::clamp(dot(p - a, along) / size, 0.0F, 1.0F) : a;
}

}  // namespace

void Strands::prepare(const ModelFile& model) {
  std::vector<Placed> rest;
  rest.reserve(model.joints.size());
  for (const Joint& joint : model.joints)
    rest.push_back(joint.parent ? rest[*joint.parent] * joint.rest : joint.rest);
  firsts_.clear();
  links_.clear();
  ties_.clear();
  std::vector<std::size_t> pointOf(model.joints.size(), model.joints.size());
  const auto link = [&](std::size_t a, std::size_t b) {
    return Link{.a = a, .b = b, .length = length(rest[points_[a].bead].at - rest[points_[b].bead].at)};
  };
  for (const Strand& strand : model.strands) {
    const std::size_t first = points_.size();
    firsts_.push_back(first);
    for (const Bead& bead : strand.beads) {
      pointOf[bead.joint] = points_.size();
      points_.push_back({.light = bead.pull < 0 ? 0 : 1 / bead.mass,
                         .bead = bead.joint,
                         .posed = bead.pull > 0,
                         .rest = rest[bead.joint].turn});
      if (points_.size() > first + 1) links_.push_back(link(points_.size() - 2, points_.size() - 1));
    }
    if (strand.closed) links_.push_back(link(points_.size() - 1, first));
  }
  for (const Tie& tie : model.ties) ties_.push_back(link(pointOf[tie.a], pointOf[tie.b]));
}

void Strands::aim(const ModelFile& model, const Placed& figure, const std::vector<Placed>& placed) {
  for (Point& point : points_) {
    point.wasTarget = point.target;
    const Placed target = figure * placed[point.bead];
    point.target = target.at;
    // A forma de repouso já é a de quem pende de pé: só pesa o que mudou desde ela.
    constexpr Vec3 down{0, -gravity, 0};
    point.weight = point.posed ? down - target.turn * (inverse(point.rest) * down) : down;
  }
  wereSolids_ = std::move(solids_);
  solids_.clear();
  for (const Capsule& capsule : model.capsules) {
    const Placed bone = figure * placed[capsule.joint];
    solids_.push_back({.a = (bone * Placed{.at = capsule.a}).at,
                       .b = (bone * Placed{.at = capsule.b}).at,
                       .radius = capsule.radius});
  }
}

void Strands::join(const std::vector<Link>& links) {
  for (const Link& link : links) {
    Point& a = points_[link.a];
    Point& b = points_[link.b];
    const Vec3 gap = b.at - a.at;
    const float size = length(gap);
    const float light = a.light + b.light;
    if (!(size > 0 && light > 0)) continue;
    const Vec3 fix = gap * ((size - link.length) / size / light);
    a.at = a.at + fix * a.light;
    b.at = b.at - fix * b.light;
  }
}

// Tira do corpo o que entrou nele. Encostado, o fio escorrega pouco.
void Strands::push(const ModelFile& model, float share) {
  for (std::size_t s = 0; s < model.strands.size(); ++s) {
    const Strand& strand = model.strands[s];
    for (std::size_t i = firsts_[s]; i < firsts_[s] + strand.beads.size(); ++i) {
      Point& point = points_[i];
      if (point.light <= 0) continue;
      for (const std::size_t hit : strand.hits) {
        const Vec3 a = mix(wereSolids_[hit].a, solids_[hit].a, share);
        const Vec3 b = mix(wereSolids_[hit].b, solids_[hit].b, share);
        const Vec3 center = nearestOn(a, b, point.at);
        const Vec3 out = point.at - center;
        const float size = length(out);
        const float least = solids_[hit].radius + strand.radius;
        if (!(size > 0) || size >= least) continue;
        point.at = center + out * (least / size);
        const Vec3 carried = (solids_[hit].a - wereSolids_[hit].a) * (1.0F / parts);
        point.before = mix(point.before, point.at - carried, 0.15F);
      }
    }
  }
}

// Uma das partes do passo. share vai de 0, o passo anterior, a 1, este.
void Strands::part(const ModelFile& model, float share) {
  for (std::size_t s = 0; s < model.strands.size(); ++s) {
    const Strand& strand = model.strands[s];
    const float calm = std::exp(-strand.calm * slice);
    const float air = std::exp(-strand.air * slice);
    for (std::size_t k = 0; k < strand.beads.size(); ++k) {
      Point& point = points_[firsts_[s] + k];
      const Vec3 target = mix(point.wasTarget, point.target, share);
      if (point.light <= 0) {
        point.before = point.at;
        point.at = target;
        continue;
      }
      const Vec3 carried = (point.target - point.wasTarget) * (1.0F / parts);
      Vec3 going = point.at - point.before;
      going = carried + (going - carried) * calm;
      going = wind_ * slice + (going - wind_ * slice) * air;
      going = going + point.weight * (strand.fall * slice * slice);
      point.before = point.at;
      point.at = point.at + going;
      const float pull = strand.beads[k].pull * 2 * std::numbers::pi_v<float> * slice;
      point.at = mix(point.at, target, pull * pull / (1 + (pull * pull)));
      const Vec3 off = point.at - target;
      const float away = length(off);
      if (away > strand.beads[k].stray) point.at = target + off * (strand.beads[k].stray / away);
    }
  }
  for (int i = 0; i < rounds; ++i) {
    join(ties_);
    join(links_);
    push(model, share);
  }
}

void Strands::step(const ModelFile& model, const Placed& figure, std::vector<Placed>& placed) {
  if (model.strands.empty()) return;
  bool fresh = points_.empty();
  if (fresh) prepare(model);
  aim(model, figure, placed);
  fresh = fresh || std::ranges::any_of(
                       points_, [](const Point& p) { return length(p.target - p.wasTarget) > farthest; });
  if (fresh) {
    wereSolids_ = solids_;
    for (Point& point : points_) point.at = point.before = point.wasTarget = point.target;
  }
  for (int i = fresh ? settling * parts : parts; i > 0; --i)
    part(model, fresh ? 1 : 1 - (static_cast<float>(i - 1) / parts));
  apply(model, figure, placed);
}

// Leva os ossos aos pontos. Cada um aponta para o seguinte, e o último segue o de antes.
void Strands::apply(const ModelFile& model, const Placed& figure, std::vector<Placed>& placed) const {
  const Quat back = inverse(figure.turn);
  const auto inside = [&](const Point& point) { return back * (point.at - figure.at); };
  for (std::size_t s = 0; s < model.strands.size(); ++s) {
    const Strand& strand = model.strands[s];
    const std::size_t count = strand.beads.size();
    std::vector<Vec3> were(count);
    for (std::size_t i = 0; i < count; ++i) were[i] = placed[strand.beads[i].joint].at;
    Quat turn;
    for (std::size_t i = 0; i < count; ++i) {
      Placed& bone = placed[strand.beads[i].joint];
      const std::size_t next = i + 1 < count ? i + 1 : (strand.closed ? 0 : i);
      const Vec3 at = inside(points_[firsts_[s] + i]);
      if (next != i) turn = between(were[next] - were[i], inside(points_[firsts_[s] + next]) - at);
      bone = {.turn = normalized(turn * bone.turn), .at = at};
    }
  }
}

}  // namespace adam
