#include "render/timeline.hpp"

#include <cstddef>
#include <cstdint>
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
  now.sunLight = mix(before.sunLight, now.sunLight, t);
  now.skyLight = mix(before.skyLight, now.skyLight, t);
  now.groundLight = mix(before.groundLight, now.groundLight, t);
  now.backdrop = mix(before.backdrop, now.backdrop, t);
  now.zenith = mix(before.zenith, now.zenith, t);
  now.clouds = mix(before.clouds, now.clouds, t);
}

Scene between(const Scene& before, Scene now, float t) {
  now.view.eye = mix(before.view.eye, now.view.eye, t);
  now.view.toward = mix(before.view.toward, now.view.toward, t);
  now.view.lens = mix(before.view.lens, now.view.lens, t);
  now.view.span = mix(before.view.span, now.view.span, t);
  now.view.exposure = mix(before.view.exposure, now.view.exposure, t);
  mixSky(before.sky, now.sky, t);
  match(before.looks, now.looks, [t](const Look& a, Look& b) {
    if (jumped(a.at, b.at)) return;
    b.at = mix(a.at, b.at, t);
    b.tint = mix(a.tint, b.tint, t);
    b.glow = mix(a.glow, b.glow, t);
    for (std::size_t row = 0; row < b.rows.size(); ++row) {
      for (std::size_t i = 0; i < b.rows[row].size(); ++i) {
        b.rows[row][i] = mix(a.rows[row][i], b.rows[row][i], t);
      }
    }
  });
  match(before.lamps, now.lamps, [t](const Lamp& a, Lamp& b) {
    if (jumped(a.at, b.at)) return;
    b.at = mix(a.at, b.at, t);
    b.light = mix(a.light, b.light, t);
    b.reach = mix(a.reach, b.reach, t);
  });
  match(before.wakes, now.wakes, [t](const WakePoint& a, WakePoint& b) {
    b.x = mix(a.x, b.x, t);
    b.skin = mix(a.skin, b.skin, t);
    b.breadth = mix(a.breadth, b.breadth, t);
    b.strength = mix(a.strength, b.strength, t);
    b.time = mix(a.time, b.time, t);
  });
  if (before.sea && now.sea && !jumped(before.sea->at, now.sea->at)) {
    now.sea->at = mix(before.sea->at, now.sea->at, t);
    now.sea->age = mix(before.sea->age, now.sea->age, t);
  }
  now.seconds = mix(before.seconds, now.seconds, t);
  return now;
}

}  // namespace

bool jumped(Vec3 before, Vec3 now) { return length(now - before) > 4; }

bool jumped(const View& before, const View& now) {
  return jumped(before.eye, now.eye) || (before.lens > 0) != (now.lens > 0) ||
         dot(normalized(before.toward - before.eye), normalized(now.toward - now.eye)) < 0.9F;
}

Scene Timeline::at(Scene latest, std::uint64_t frame, float part) {
  if (latest_ && latest_->frame < frame) {
    earlier_ = std::move(latest_);
  } else if (latest_ && latest_->frame > frame) {
    earlier_.reset();
  }
  latest_ = {.scene = std::move(latest), .frame = frame};
  if (part >= 1 || !earlier_ || jumped(earlier_->scene.view, latest_->scene.view)) return latest_->scene;
  // Se um desenho perdeu passos, o anterior guardado é mais velho que o do passo passado.
  const auto gap = static_cast<float>(frame - earlier_->frame);
  return between(earlier_->scene, latest_->scene, (gap - 1 + part) / gap);
}

}  // namespace adam
