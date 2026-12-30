#include "jogo/captions.hpp"

#include <vector>

#include "estado/schema.hpp"
#include "estado/world.hpp"

namespace adam {

void stepCaptions(World& world) {
  const auto component = world.schema().component("caption");
  const auto field = world.schema().field("saysLeft");
  if (!component || !field) return;
  std::vector<EntityId> all;
  world.each(World::bit(*component), all);
  for (const EntityId id : all) {
    const double left = world.read<double>(id, *field) - (1.0 / 60);
    world.write(id, *field, left);
    if (left <= 0) world.destroy(id);
  }
}

}  // namespace adam
