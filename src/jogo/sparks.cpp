#include "jogo/sparks.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <map>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "base/error.hpp"
#include "estado/probe.hpp"
#include "estado/random.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"
#include "estado/spark.hpp"
#include "estado/world.hpp"

namespace adam {
namespace {

constexpr double most = 4096;     // partículas vivas de um emissor com ricochet
constexpr int pieces = 24;        // raios que acompanham a curva de um voo
constexpr float gap = 0.01F;      // a distância a que uma delas fica do que tocou, em metros
constexpr float slowest = 0.25F;  // abaixo disso ela não quica mais, em m/s
constexpr float still = 0.7F;     // o quanto sobra da velocidade ao longo da superfície a cada batida

struct Source {
  EntityId id;
  Vec3 at, launch, scatter, area, drift, veer;
  float rate = 0, life = 0, drag = 0, pull = 0, rebound = 0;
  double from = 0, until = 0;
};

template <class T>
T fieldIn(const World& world, EntityId id, std::string_view name) {
  const auto field = world.schema().field(name);
  return field ? world.read<T>(id, *field) : T{};
}
float numberIn(const World& world, EntityId id, std::string_view name) {
  return static_cast<float>(fieldIn<double>(world, id, name));
}

std::vector<Source> sourcesIn(const World& world) {
  const auto component = world.schema().component("emitter");
  if (!component) return {};
  std::vector<EntityId> found;
  world.each(world.schema().withNeeds(*component), found);
  std::vector<Source> out;
  for (const EntityId id : found) {
    const float rebound = numberIn(world, id, "ricochet");
    if (rebound < 0) continue;
    out.push_back({.id = id,
                   .at = fieldIn<Vec3>(world, id, "at"),
                   .launch = quatFrom(fieldIn<Vec3>(world, id, "turn")) * fieldIn<Vec3>(world, id, "launch"),
                   .scatter = fieldIn<Vec3>(world, id, "scatter"),
                   .area = fieldIn<Vec3>(world, id, "birthArea"),
                   .drift = fieldIn<Vec3>(world, id, "drift"),
                   .veer = fieldIn<Vec3>(world, id, "veer"),
                   .rate = numberIn(world, id, "emitRate"),
                   .life = numberIn(world, id, "lifetime"),
                   .drag = std::max(numberIn(world, id, "airDrag"), 0.0F),
                   .pull = numberIn(world, id, "pull"),
                   .rebound = std::min(rebound, 1.0F),
                   .from = fieldIn<double>(world, id, "emitFrom"),
                   .until = fieldIn<double>(world, id, "emitUntil")});
  }
  return out;
}

Vec3 placeAt(const Source& source, const SparkLeg& leg, float age) {
  const Travelled moved = travelled(source.drag, age);
  return leg.at + (leg.speed * moved.went) - Vec3{0, source.pull * moved.fell, 0};
}

Vec3 speedAt(const Source& source, const SparkLeg& leg, float age) {
  const float kept = std::exp(-source.drag * age);
  const float fall = source.drag < 0.01F ? age : (1 - kept) / source.drag;
  return (leg.speed * kept) - Vec3{0, source.pull * fall, 0};
}

// Como ela sai de uma batida.
SparkLeg after(const Source& source, const Finding& touched, Vec3 speed, float age) {
  const Vec3 into = touched.normal * dot(speed, touched.normal);
  const Vec3 out = (into * -source.rebound) + ((speed - into) * (source.rebound > 0 ? still : 0));
  const bool rests = length(into) * source.rebound < slowest;
  return {.at = touched.at + (touched.normal * gap),
          .age = age,
          .speed = rests ? Vec3{} : out,
          .resting = rests ? 1.0F : 0.0F};
}

Result<SparkFlight> trace(const Source& source, std::int64_t number, float age, Probe* ground) {
  Random random{.state =
                    (static_cast<std::uint64_t>(source.id.slot) << 40U) ^ static_cast<std::uint64_t>(number)};
  const auto side = [&random] { return static_cast<float>((random.unit() * 2) - 1); };
  const auto spread = [&side](Vec3 size) { return Vec3{size.x * side(), size.y * side(), size.z * side()}; };
  const Behind from = behind(source.at, source.drift, source.veer, age);
  SparkLeg leg{.at = from.at + (from.turn * spread(source.area * 0.5F)),
               .age = 0,
               .speed = from.turn * (source.launch + spread(source.scatter)),
               .resting = 0};
  SparkFlight flight;
  flight.fill(leg);
  if (ground == nullptr) return flight;
  const float step = source.life / static_cast<float>(pieces);
  float since = 0;  // desde o começo do trecho
  Vec3 here = leg.at;
  std::size_t used = 1;
  for (int i = 0; i < pieces && leg.resting == 0 && used < flight.size(); ++i) {
    since += step;
    const Vec3 next = placeAt(source, leg, since);
    const auto touched =
        ground->first({.from = here, .to = next, .radius = 0, .choice = {.skip = source.id, .groups = {}}});
    if (!touched) return std::unexpected(touched.error());
    here = next;
    if (!*touched) continue;
    const float whole = length(next - placeAt(source, leg, since - step));
    const float part = whole > 1e-6F ? std::min((*touched)->distance / whole, 1.0F) : 0;
    const float when = since - (step * (1 - part));
    const bool last = used + 1 == flight.size();
    leg = after(source, **touched, speedAt(source, leg, when), leg.age + when);
    if (last) leg = {.at = leg.at, .age = leg.age, .speed = {}, .resting = 1};
    std::fill(flight.begin() + static_cast<std::ptrdiff_t>(used), flight.end(), leg);
    ++used;
    since = 0;
    here = leg.at;
  }
  return flight;
}

}  // namespace

Result<void> Sparks::follow(const World& world, Probe* ground) {
  if (frame_ == world.frame()) return {};
  // Um salto na partida, ou a volta a uma foto: as vivas são traçadas de novo, com a cena de agora.
  const bool next = frame_ && *frame_ + 1 == world.frame();
  // Sem a física, no quadro da abertura, elas atravessam tudo: no seguinte são traçadas de novo.
  frame_ = ground != nullptr ? std::optional(world.frame()) : std::nullopt;
  std::map<std::uint32_t, SparkTrail> before;
  if (next) {
    for (SparkTrail& trail : trails_) before.emplace(trail.id.slot, std::move(trail));
  }
  trails_.clear();
  std::map<std::uint32_t, std::int64_t> newest;
  for (const Source& source : sourcesIn(world)) {
    if (source.rate <= 0 || source.life <= 0) continue;
    const double alive = std::ceil(static_cast<double>(source.rate) * source.life) + 1;
    if (alive > most) {
      return std::unexpected(Error{std::format(
          "emissor com {:.0f} partículas vivas (emitRate × lifetime) e ricochet; o máximo é {:.0f}", alive,
          most)});
    }
    const double clock = (static_cast<double>(world.frame()) / 60) - source.from;
    // Entre dois passos a imagem ainda mostra as mais velhas do passo anterior.
    const auto room = static_cast<std::size_t>(alive + std::ceil(source.rate / 30.0) + 2);
    SparkTrail trail{.id = source.id, .flights = {}};
    const auto last = before.find(source.id.slot);
    std::int64_t done = -1;
    if (last != before.end() && last->second.id == source.id && last->second.flights.size() == room) {
      trail = std::move(last->second);
      done = newest_[source.id.slot];
    }
    trail.flights.resize(room);
    std::int64_t now = clock < 0 ? -1 : static_cast<std::int64_t>(std::floor(clock * source.rate));
    if (source.until > 0) {
      now =
          std::min(now, static_cast<std::int64_t>(std::ceil((source.until - source.from) * source.rate)) - 1);
    }
    for (std::int64_t n = std::max(done + 1, now - static_cast<std::int64_t>(room) + 1); n <= now; ++n) {
      if (n < 0) continue;
      const double born = static_cast<double>(n) / source.rate;
      const auto flight = trace(source, n, static_cast<float>(clock - born), ground);
      if (!flight) return std::unexpected(flight.error());
      trail.flights[static_cast<std::size_t>(n) % room] = *flight;
    }
    newest[source.id.slot] = std::max(done, now);
    trails_.push_back(std::move(trail));
  }
  newest_ = std::move(newest);
  return {};
}

}  // namespace adam
