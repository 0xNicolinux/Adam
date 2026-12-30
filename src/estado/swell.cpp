#include "estado/swell.hpp"

#include <cmath>
#include <cstddef>
#include <expected>
#include <format>
#include <stdexcept>
#include <string_view>
#include <vector>

#include "base/error.hpp"
#include "base/math.hpp"
#include "estado/schema.hpp"
#include "estado/world.hpp"

namespace adam {

Swells::Rise Swells::at(double x, double z) const {
  Rise out;
  for (std::size_t i = 0; i < count; ++i) {
    const One& one = list.at(i);
    const double turn = (one.x * x) + (one.z * z) - (one.pace * seconds);
    const double steep = cos(turn) * one.height;
    out.height += sin(turn) * one.height;
    out.slopeX += one.x * steep;
    out.slopeZ += one.z * steep;
    out.speed -= one.pace * steep;
  }
  return out;
}

Result<Swells> readSwells(const World& world) {
  Swells out;
  const Schema& schema = world.schema();
  const auto component = schema.component("swell");
  if (!component) return out;
  const auto field = [&](std::string_view name) {
    const auto found = schema.field(name);
    if (!found) throw std::logic_error("faltam os componentes da ondulação");
    return *found;
  };
  std::vector<EntityId> found;
  world.each(schema.withNeeds(*component), found);
  out.seconds = std::fmod(static_cast<double>(world.frame()) / 60, 3600);
  for (const EntityId id : found) {
    const double high = world.read<double>(id, field("swellHigh"));
    const double wide = world.read<double>(id, field("swellLong"));
    const double turn = world.read<double>(id, field("swellTurn"));
    if (high == 0) continue;
    if (!(wide >= 1 && wide <= 1000 && high > 0 && high <= wide / 7) || !std::isfinite(turn)) {
      return std::unexpected(
          Error{std::format("objeto {}: swellLong vai de 1 a 1000 metros, e swellHigh, até um sétimo dele: "
                            "mais alta, ela quebraria",
                            id.slot)});
    }
    if (out.count == Swells::most)
      return std::unexpected(Error{std::format("um mar tem até {} ondulações", Swells::most)});
    const double k = 6.283185307179586 / wide;
    out.list.at(out.count++) = {
        .x = sin(turn) * k, .z = cos(turn) * k, .pace = std::sqrt(9.81 * k), .height = high / 2};
  }
  return out;
}

}  // namespace adam
