#include "estado/pool.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

#include "base/math.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"
#include "estado/world.hpp"

namespace adam {
namespace {

constexpr double fullTurn = 6.283185307179586;

template <class T>
T valueOf(const World& world, EntityId id, std::string_view name) {
  const auto field = world.schema().field(name);
  if (!field) throw std::logic_error("faltam os componentes da água");
  return world.read<T>(id, *field);
}

// Igual a swayed em shaders/pool.slang.
std::pair<double, double> swayed(double x, double z, double longest) {
  const double a = x / longest;
  const double b = z / longest;
  return {x + (longest * ((0.15 * sin((b * 1.5) + 1.3)) + (0.19 * sin((a * 0.82) - (b * 0.58))))),
          z + (longest * ((0.17 * sin((a * 1.3) + 0.4)) + (0.15 * sin((b * 0.91) + (a * 0.53)))))};
}

}  // namespace

Basin::Basin(const World& world, EntityId id) : at_(valueOf<Vec3>(world, id, "at")) {
  const Quat turn = quatFrom(valueOf<Vec3>(world, id, "turn"));
  right_ = turn * Vec3{1, 0, 0};
  up_ = turn * Vec3{0, 1, 0};
  forward_ = turn * Vec3{0, 0, 1};
  const Vec3 size = valueOf<Vec3>(world, id, "poolSize");
  half_ = {std::max(size.x / 2, 0.01F), std::max(size.y, 0.01F), std::max(size.z / 2, 0.01F)};
  // O relógio do desenho, que volta a zero a cada hora.
  const double seconds = std::fmod(static_cast<double>(world.frame()) / 60, 3600);
  addRipples(world, id, seconds);
  addRings(world, static_cast<double>(world.frame()) / 60);
}

void Basin::addRipples(const World& world, EntityId id, double seconds) {
  const double waves = std::max(valueOf<double>(world, id, "poolWaves"), 0.0);
  longest_ = std::max(valueOf<double>(world, id, "poolWaveSize"), 0.05);
  seconds_ = seconds;
  const Vec3 wind = valueOf<Vec3>(world, id, "poolWind");
  const Vec3 flow = valueOf<Vec3>(world, id, "poolFlow");
  flowX_ = dot(flow, right_);
  flowZ_ = dot(flow, forward_);
  const double windX = dot(wind, right_);
  const double windZ = dot(wind, forward_);
  const bool still = windX == 0 && windZ == 0;
  const double base = still ? 0 : atan2(windZ, windX);
  for (std::size_t i = 0; i < rippleCount; ++i) {
    const PoolWave& kind = poolWaves.at(i);
    const double angle = base + (still ? static_cast<double>(i) * 2.399963 : kind.aside);
    const double x = cos(angle);
    const double z = sin(angle);
    const double k = fullTurn / (kind.size * longest_);
    const double pace = std::sqrt(9.81 * k);
    ripples_.at(i) = {.x = x,
                      .z = z,
                      .k = k,
                      .turn = kind.phase - (pace * seconds),
                      .height = kind.height * waves,
                      .pace = pace};
  }
}

void Basin::addRings(const World& world, double seconds) {
  const auto component = world.schema().component("waterRing");
  if (!component) return;
  std::vector<EntityId> found;
  world.each(world.schema().withNeeds(*component), found);
  for (const EntityId id : found) {
    const double age = seconds - valueOf<double>(world, id, "ringFrom");
    const double height = valueOf<double>(world, id, "ringHeight");
    const Vec3 path = valueOf<Vec3>(world, id, "at") - at_;
    if (!(age >= 0 && age <= 5 && height > 0) || std::abs(dot(path, up_)) > half_.y + 1) continue;
    rings_.push_back({.x = dot(path, right_), .z = dot(path, forward_), .age = age, .height = height});
  }
}

Basin::Surface Basin::surface(double x, double z) const {
  Surface out{.alongX = flowX_, .alongZ = flowZ_};
  const auto [swayedX, swayedZ] = swayed(x - (flowX_ * seconds_), z - (flowZ_ * seconds_), longest_);
  for (const Ripple& wave : ripples_) {
    if (wave.height <= 0) break;
    const double turn = (((wave.x * swayedX) + (wave.z * swayedZ)) * wave.k) + wave.turn;
    const double high = sin(turn) * wave.height;
    const double steep = cos(turn) * wave.height;
    out.height += high;
    out.slopeX += wave.x * steep * wave.k;
    out.slopeZ += wave.z * steep * wave.k;
    // A água gira no lugar: vai com a onda na crista e volta no vale.
    out.alongX += wave.x * high * wave.pace;
    out.alongZ += wave.z * high * wave.pace;
    out.up -= steep * wave.pace;
  }
  for (const Ring& ring : rings_) {
    const double awayX = x - ring.x;
    const double awayZ = z - ring.z;
    const double far = std::max(std::sqrt((awayX * awayX) + (awayZ * awayZ)), 1e-3);
    const double broad = std::max(ring.height / 0.03, 1.0);
    const double crest = far - (ring.age * 1.1);
    const double wide = (0.18 * broad) + (ring.age * 0.12);
    const double k = fullTurn / ((0.28 * broad) + (ring.age * 0.05));
    const double near = exp(-crest * crest / (wide * wide)) * exp(-ring.age * 1.1) * ring.height *
                        std::clamp(ring.age * 6, 0.0, 1.0);
    const double slope = near * ((cos(crest * k) * k) - (sin(crest * k) * 2 * crest / (wide * wide)));
    out.height += near * sin(crest * k);
    out.slopeX += awayX / far * slope;
    out.slopeZ += awayZ / far * slope;
  }
  return out;
}

std::optional<WaterPoint> Basin::at(Vec3 point) const {
  const Vec3 path = point - at_;
  const float x = dot(path, right_);
  const float y = dot(path, up_);
  const float z = dot(path, forward_);
  if (std::abs(x) > half_.x || std::abs(z) > half_.z || y < -half_.y) return std::nullopt;
  const Surface s = surface(x, z);
  const auto small = [](double value) { return static_cast<float>(value); };
  return WaterPoint{.depth = s.height - y,
                    .normal = normalized(up_ - (right_ * small(s.slopeX)) - (forward_ * small(s.slopeZ))),
                    .speed = (right_ * small(s.alongX)) + (up_ * small(s.up)) + (forward_ * small(s.alongZ)),
                    .still = true};
}

}  // namespace adam
