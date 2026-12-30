#include "jogo/room.hpp"

#include <algorithm>
#include <cstddef>
#include <expected>
#include <numbers>
#include <optional>
#include <string_view>

#include "base/error.hpp"
#include "base/math.hpp"
#include "estado/columns.hpp"
#include "estado/probe.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"
#include "estado/world.hpp"

namespace adam {
namespace {

constexpr float slack = 0.06F;   // o que uma parede encostada pode entrar no corpo
constexpr float elbow = 0.45F;   // a folga de wide
constexpr float ringGap = 0.4F;  // de quanto em quanto ele procura,
constexpr int rings = 8;         // e quantas vezes: até uns 3 m
constexpr int rays = 12;

bool isListed(std::string_view list, std::string_view name) {
  if (name.empty()) return false;
  for (std::size_t at = list.find(name); at != std::string_view::npos; at = list.find(name, at + 1)) {
    const std::size_t end = at + name.size();
    if ((at == 0 || list[at - 1] == ' ') && (end == list.size() || list[end] == ' ')) return true;
  }
  return false;
}

}  // namespace

Room::Room(const World& world, Probe& probe, EntityId id)
    : world_(world),
      probe_(probe),
      id_(id),
      size_(EntityView(world, id).vector("size")),
      flat_(EntityView(world, id).get<bool>("flat")) {
  if (EntityView(world, id).text("shape") == "sphere") size_ = {size_.x, size_.x, size_.x};
  if (!(size_.z > 0)) size_.z = size_.x;
}

// Caixa solta ele empurra, e pedaço de corpo caído não segura ninguém.
bool Room::minds(EntityId other) const {
  const EntityView body(world_, other);
  if (!body.has("body") || body.has("limb")) return false;
  if (body.text("kind") == "dynamic" && !body.has("walker")) return false;
  return !isListed(EntityView(world_, id_).text("ignores"), body.text("group")) &&
         !isListed(body.text("ignores"), EntityView(world_, id_).text("group"));
}

Result<std::optional<float>> Room::floorUnder(Vec3 from, float depth) {
  const auto found =
      probe_.along({.from = from, .to = from - Vec3{0, depth, 0}, .choice = {.skip = id_, .groups = {}}});
  if (!found) return std::unexpected(found.error());
  const auto floor = std::ranges::find_if(*found, [&](const Finding& hit) { return minds(hit.entity); });
  if (floor == found->end() || floor->normal.y < 0.6F) return std::nullopt;
  return floor->at.y;
}

Result<bool> Room::isOpen(Vec3 from, Vec3 to) {
  const auto found =
      probe_.along({.from = from, .to = to, .radius = 0.12F, .choice = {.skip = id_, .groups = {}}});
  if (!found) return std::unexpected(found.error());
  return std::ranges::none_of(*found, [&](const Finding& hit) { return minds(hit.entity); });
}

Result<std::optional<Vec3>> Room::at(Vec3 low, bool wide) {
  const auto floor = floorUnder(low + Vec3{0, 0.05F, 0}, size_.y);
  if (!floor) return std::unexpected(floor.error());
  // Boiando, ou no ar, ele fica de pé em volta de onde está.
  const float bottom = floor->value_or(low.y);
  const Vec3 middle{low.x, bottom + (size_.y / 2) + 0.01F, low.z};
  const float around = wide ? elbow : -slack;
  const auto inside =
      probe_.inside({.at = middle + Vec3{0, slack, 0},
                     .size = {size_.x + around, size_.y - (4 * slack), flat_ ? 0.1F : size_.z + around},
                     .choice = {.skip = id_, .groups = {}}});
  if (!inside) return std::unexpected(inside.error());
  const bool blocked = std::ranges::any_of(*inside, [&](EntityId other) { return minds(other); });
  return blocked ? std::nullopt : std::optional(middle);
}

Result<std::optional<Vec3>> Room::near(Vec3 low) {
  const float knee = 0.25F;
  const auto under = floorUnder(low + Vec3{0, 0.05F, 0}, size_.y);
  if (!under) return std::unexpected(under.error());
  const Vec3 start{low.x, std::max(low.y, under->value_or(low.y) + knee), low.z};
  // Primeiro com folga; em um corredor apertado, do jeito que der.
  for (const bool wide : {true, false}) {
    for (int ring = 1; ring <= rings; ++ring) {
      for (int i = 0; i < rays; ++i) {
        const double angle = 2 * std::numbers::pi * i / rays;
        if (flat_ && i % (rays / 2) != 0) continue;
        const Vec3 way{static_cast<float>(cos(angle)), 0, flat_ ? 0 : static_cast<float>(sin(angle))};
        const Vec3 spot = start + way * (ringGap * static_cast<float>(ring));
        const auto floor = floorUnder(spot, knee + 0.6F);
        if (!floor) return std::unexpected(floor.error());
        if (!*floor || **floor > start.y) continue;
        const auto free = at({spot.x, **floor + 0.05F, spot.z}, wide);
        if (!free) return std::unexpected(free.error());
        if (!*free) continue;
        const auto open = isOpen(start, spot);
        if (!open) return std::unexpected(open.error());
        if (*open) return *free;
      }
    }
  }
  return std::nullopt;
}

}  // namespace adam
