#include "estado/world.hpp"

#include <doctest.h>

#include <cstdint>
#include <string>
#include <vector>

#include "estado/schema.hpp"
#include "must.hpp"

namespace {

adam::Schema schema() {
  auto built = adam::Schema::build({{"boat", {{"hp", 3.0}, {"name", std::string("Maré")}}},
                                    {"body", {{"at", adam::Vec3{1, 2, 3}}}},
                                    {"state", {{"score", 0.0}}}});
  REQUIRE(built);
  return *built;
}

}  // namespace

TEST_CASE("componentes não dependem da ordem do arquivo") {
  const auto other = adam::Schema::build({{"state", {{"score", 7.0}}},
                                          {"body", {{"at", adam::Vec3{}}}},
                                          {"boat", {{"name", std::string()}, {"hp", 1.0}}}});
  REQUIRE(other);
  CHECK(other->hash() == schema().hash());
  CHECK(other->field("hp") == schema().field("hp"));
  const auto changed = adam::Schema::build({{"state", {{"score", false}}}});
  REQUIRE(changed);
  CHECK(changed->hash() != schema().hash());
}

TEST_CASE("lugar reaproveitado não confunde referências antigas") {
  adam::World world(schema());
  const std::uint32_t boat = must(world.schema().component("boat"));
  const std::uint32_t hp = must(world.schema().field("hp"));
  const auto first = must(world.spawn());
  world.add(first, boat);
  world.write(first, hp, 9.0);
  world.destroy(first);
  world.destroy(first);
  CHECK(world.alive(first));
  std::vector<adam::EntityId> found;
  world.each(adam::World::bit(boat), found);
  CHECK(found.empty());

  world.endStep();
  CHECK_FALSE(world.alive(first));
  const auto second = must(world.spawn());
  CHECK(second.slot == first.slot);
  CHECK(second != first);
  world.add(second, boat);
  CHECK(world.read<double>(second, hp) == 3.0);
  CHECK(world.text(world.read<adam::TextId>(second, must(world.schema().field("name")))) == "Maré");
}

TEST_CASE("foto guarda objetos, textos e sorteio") {
  adam::World world(schema());
  for (int i = 0; i < 5; ++i) world.add(must(world.spawn()), must(world.schema().component("body")));
  world.destroy({.slot = 2, .generation = 1});
  world.random().state = 42;
  world.endStep();
  const auto photo = world.photo();
  auto opened = adam::World::open(schema(), photo);
  REQUIRE(opened);
  CHECK(opened->photo() == photo);
  CHECK(opened->frame() == 1);
  CHECK(opened->random().next() == world.random().next());
  CHECK(opened->spawn() == world.spawn());
}
