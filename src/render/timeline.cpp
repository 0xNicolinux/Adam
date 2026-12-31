#include "render/timeline.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

#include "estado/schema.hpp"
#include "render/matrix.hpp"
#include "render/scene.hpp"

namespace adam {
namespace {

float mix(float a, float b, float t) { return a + ((b - a) * t); }
double mix(double a, double b, float t) { return a + ((b - a) * t); }
Vec3 mix(Vec3 a, Vec3 b, float t) { return a + (b - a) * t; }

// Entre dois passos seguidos o giro é pequeno: misturar os números basta.
Rows mix(const Rows& a, Rows b, float t) {
  for (std::size_t row = 0; row < b.size(); ++row) {
    for (std::size_t i = 0; i < b[row].size(); ++i) b[row][i] = mix(a[row][i], b[row][i], t);
  }
  return b;
}

// Chama change(antigo, novo) para cada item de now que já existia em before.
template <class T, class Change>
void match(const std::vector<T>& before, std::vector<T>& now, Change change) {
  std::unordered_map<std::uint32_t, const T*> known;
  known.reserve(before.size());
  for (const T& item : before) known.emplace(item.id.slot, &item);
  for (T& item : now) {
    const auto found = known.find(item.id.slot);
    if (found != known.end() && found->second->id == item.id) change(*found->second, item);
  }
}

void mixSky(const Sky& before, Sky& now, float t) {
  now.sunFrom = normalized(mix(before.sunFrom, now.sunFrom, t));
  if (length(now.sunFrom) == 0) now.sunFrom = before.sunFrom;
  now.disc = mix(before.disc, now.disc, t);
  now.sunLight = mix(before.sunLight, now.sunLight, t);
  now.skyLight = mix(before.skyLight, now.skyLight, t);
  now.groundLight = mix(before.groundLight, now.groundLight, t);
  now.backdrop = mix(before.backdrop, now.backdrop, t);
  now.zenith = mix(before.zenith, now.zenith, t);
  now.clouds = mix(before.clouds, now.clouds, t);
  now.haze = mix(before.haze, now.haze, t);
  now.photoPower = mix(before.photoPower, now.photoPower, t);
  now.aroundPower = mix(before.aroundPower, now.aroundPower, t);
  now.hazeStart = mix(before.hazeStart, now.hazeStart, t);
  now.hazeDrop = mix(before.hazeDrop, now.hazeDrop, t);
  now.hazeMost = mix(before.hazeMost, now.hazeMost, t);
  now.hazeGlow = mix(before.hazeGlow, now.hazeGlow, t);
  now.hazeTint = mix(before.hazeTint, now.hazeTint, t);
  now.bend = mix(before.bend, now.bend, t);
  now.rays = mix(before.rays, now.rays, t);
  // Quando a segunda foto passa a ser a primeira, o que era 1 vira 0 de uma vez.
  if (before.photo == now.photo && before.photoNext == now.photoNext)
    now.photoMix = mix(before.photoMix, now.photoMix, t);
}

void mixGrade(const Grade& before, Grade& now, float t) {
  now.bloom = mix(before.bloom, now.bloom, t);
  now.adaptation = mix(before.adaptation, now.adaptation, t);
  now.contrast = mix(before.contrast, now.contrast, t);
  now.saturation = mix(before.saturation, now.saturation, t);
  now.warmth = mix(before.warmth, now.warmth, t);
  now.vignette = mix(before.vignette, now.vignette, t);
  now.shadows = mix(before.shadows, now.shadows, t);
  now.lights = mix(before.lights, now.lights, t);
}

void mixClouds(const CloudLayer& before, CloudLayer& now, float t) {
  now.base = mix(before.base, now.base, t);
  now.top = mix(before.top, now.top, t);
  now.cover = mix(before.cover, now.cover, t);
  now.thick = mix(before.thick, now.thick, t);
  now.size = mix(before.size, now.size, t);
  now.shadow = mix(before.shadow, now.shadow, t);
  now.tint = mix(before.tint, now.tint, t);
}

// Em metros por passo.
constexpr float leap = 4;

Scene between(const Scene& before, Scene now, float t) {
  const Vec3 carried = now.view.eye - before.view.eye;
  now.view.eye = mix(before.view.eye, now.view.eye, t);
  now.view.toward = mix(before.view.toward, now.view.toward, t);
  now.view.tilt = mix(before.view.tilt, now.view.tilt, t);
  now.view.lens = mix(before.view.lens, now.view.lens, t);
  now.view.span = mix(before.view.span, now.view.span, t);
  now.view.exposure = mix(before.view.exposure, now.view.exposure, t);
  mixSky(before.sky, now.sky, t);
  mixGrade(before.grade, now.grade, t);
  mixClouds(before.clouds, now.clouds, t);
  match(before.looks, now.looks, [t, carried](const Look& a, Look& b) {
    if (jumped(a.at, b.at, carried)) return;
    b.at = mix(a.at, b.at, t);
    b.tint = mix(a.tint, b.tint, t);
    b.glow = mix(a.glow, b.glow, t);
    b.dials = mix(a.dials, b.dials, t);
    b.dialTint = mix(a.dialTint, b.dialTint, t);
    b.opacity = mix(a.opacity, b.opacity, t);
    if (!mirrored(a, b)) b.rows = mix(a.rows, b.rows, t);
    if (a.bones.size() != b.bones.size()) return;
    for (std::size_t i = 0; i < b.bones.size(); ++i) b.bones[i] = mix(a.bones[i], b.bones[i], t);
  });
  match(before.lamps, now.lamps, [t, carried](const Lamp& a, Lamp& b) {
    if (jumped(a.at, b.at, carried)) return;
    b.at = mix(a.at, b.at, t);
    b.light = mix(a.light, b.light, t);
    b.reach = mix(a.reach, b.reach, t);
  });
  match(before.fogs, now.fogs, [t, carried](const Fog& a, Fog& b) {
    if (jumped(a.at, b.at, carried)) return;
    b.at = mix(a.at, b.at, t);
    b.size = mix(a.size, b.size, t);
    b.sight = mix(a.sight, b.sight, t);
  });
  match(before.pools, now.pools, [t, carried](const Pool& a, Pool& b) {
    if (!jumped(a.at, b.at, carried)) b.at = mix(a.at, b.at, t);
    b.waves = mix(a.waves, b.waves, t);
  });
  match(before.decals, now.decals, [t, carried](const Decal& a, Decal& b) {
    if (jumped(a.at, b.at, carried)) return;
    b.at = mix(a.at, b.at, t);
    b.right = normalized(mix(a.right, b.right, t));
    b.up = normalized(mix(a.up, b.up, t));
    b.forward = normalized(mix(a.forward, b.forward, t));
    b.show = mix(a.show, b.show, t);
  });
  now.screen.dials = mix(before.screen.dials, now.screen.dials, t);
  now.screen.tint = mix(before.screen.tint, now.screen.tint, t);
  now.lens.focus = mix(before.lens.focus, now.lens.focus, t);
  now.lens.blur = mix(before.lens.blur, now.lens.blur, t);
  match(before.emitters, now.emitters, [t, carried](const Emitter& a, Emitter& b) {
    if (!jumped(a.data.at, b.data.at, carried)) b.data.at = mix(a.data.at, b.data.at, t);
  });
  match(before.wakes, now.wakes, [t](const WakePoint& a, WakePoint& b) {
    b.x = mix(a.x, b.x, t);
    b.skin = mix(a.skin, b.skin, t);
    b.breadth = mix(a.breadth, b.breadth, t);
    b.strength = mix(a.strength, b.strength, t);
    b.time = mix(a.time, b.time, t);
  });
  match(before.hulls, now.hulls, [t, carried](const Hull& a, Hull& b) {
    if (jumped(a.at, b.at, carried)) return;
    b.at = mix(a.at, b.at, t);
    b.along = normalized(mix(a.along, b.along, t));
    b.up = normalized(mix(a.up, b.up, t));
    b.froth = mix(a.froth, b.froth, t);
  });
  match(before.seas, now.seas, [t, carried](const Sea& a, Sea& b) {
    if (jumped(a.at, b.at, carried)) return;
    b.at = mix(a.at, b.at, t);
    b.age = mix(a.age, b.age, t);
    b.size = mix(a.size, b.size, t);
  });
  now.seconds = mix(before.seconds, now.seconds, t);
  return now;
}

}  // namespace

bool mirrored(const Look& before, const Look& now) {
  if (!now.part) return false;
  float same = 0;
  for (std::size_t row = 0; row < now.rows.size(); ++row) same += before.rows[row][0] * now.rows[row][0];
  return same < 0;
}

bool jumped(Vec3 before, Vec3 now, Vec3 carried) {
  return length(now - before) > leap && length(now - before - carried) > leap;
}

bool jumped(const View& before, const View& now) {
  // Quem já vinha depressa continua depressa: um avião a 300 m/s anda 5 m por passo. A folga cobre passos
  // perdidos.
  return length(now.eye - before.eye) > leap + (4 * length(now.stride)) ||
         (before.lens > 0) != (now.lens > 0) ||
         dot(normalized(before.toward - before.eye), normalized(now.toward - now.eye)) < 0.9F;
}

Scene Timeline::at(Scene latest, std::uint64_t frame, float part) {
  if (latest_ && latest_->frame < frame) {
    earlier_ = std::move(latest_);
  } else if (latest_ && latest_->frame > frame) {
    earlier_.reset();
  }
  Vec3 pace;
  if (earlier_) {
    pace = (latest.view.eye - earlier_->scene.view.eye) * (1 / static_cast<float>(frame - earlier_->frame));
    // O corte é um arranque que nenhuma câmera dá: 4 m a mais por passo de um passo para o outro.
    latest.view.stride = length(pace - earlier_->pace) > leap ? Vec3{} : pace;
  }
  latest_ = {.scene = std::move(latest), .frame = frame, .pace = pace};
  return shown(*latest_, part);
}

std::optional<Scene> Timeline::again(std::uint64_t frame, float part) const {
  if (!latest_ || latest_->frame != frame) return std::nullopt;
  return shown(*latest_, part);
}

Scene Timeline::shown(const Moment& latest, float part) const {
  if (part >= 1 || !earlier_ || jumped(earlier_->scene.view, latest.scene.view)) return latest.scene;
  // Se um desenho perdeu passos, o anterior guardado é mais velho que o do passo passado.
  const auto gap = static_cast<float>(latest.frame - earlier_->frame);
  return between(earlier_->scene, latest.scene, (gap - 1 + part) / gap);
}

}  // namespace adam
