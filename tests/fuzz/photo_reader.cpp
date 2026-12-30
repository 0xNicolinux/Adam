// Estraga uma foto boa de todas as formas e a abre. Qualquer acesso errado à memória derruba o teste.
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "base/hash.hpp"
#include "estado/photo_format.hpp"
#include "estado/schema.hpp"
#include "estado/world.hpp"
#include "must.hpp"

namespace {

adam::Schema schema() {
  return *adam::Schema::build(
      {{"boat", {{"hp", 3.0}, {"name", std::string("a")}, {"target", adam::EntityId{}}}},
       {"state", {{"on", true}}}});
}

std::vector<std::byte> goodPhoto() {
  adam::World world(schema());
  for (int i = 0; i < 3; ++i) world.add(must(world.spawn()), 0);
  world.destroy({.slot = 1, .generation = 1});
  world.endStep();
  return world.photo(std::vector<std::byte>(20));
}

adam::Schema otherSchema() {
  return *adam::Schema::build(
      {{"boat", {{"hp", std::string("b")}, {"name", std::string("a")}, {"more", 2.0}}},
       {"added", {{"size", adam::Vec3{}}}},
       {"state", {{"target", adam::EntityId{}}, {"on", true}}}});
}

// Refaz o resumo, para o erro chegar além da primeira barreira.
void seal(std::vector<std::byte>& photo) {
  adam::PhotoHeader header;
  std::memcpy(&header, photo.data(), sizeof(header));
  header.body = adam::hashLong(std::span(photo).subspan(sizeof(header)));
  std::memcpy(photo.data(), &header, sizeof(header));
}

// Usa tudo o que a foto diz que existe.
void use(adam::World world) {
  std::vector<adam::EntityId> found;
  world.each(adam::World::bit(0), found);
  for (const adam::EntityId id : found) {
    (void)world.text(world.read<adam::TextId>(id, must(world.schema().field("name"))));
    (void)world.alive(world.read<adam::EntityId>(id, must(world.schema().field("target"))));
    world.destroy(id);
  }
  (void)world.read<bool>(world.state(), must(world.schema().field("on")));
  world.endStep();
  if (const auto id = world.spawn()) world.add(*id, 0);
  if (!adam::World::open(schema(), world.photo())) std::abort();
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  static const std::vector<std::byte> good = goodPhoto();
  std::vector<std::byte> photo = good;
  const std::span<const std::uint8_t> input(data, size);
  // Trincas: onde (2 bytes) e o novo valor. Uma sobra corta o fim do arquivo.
  for (std::size_t i = 0; i + 2 < size; i += 3) {
    const std::size_t at =
        sizeof(adam::PhotoHeader) + (input[i] | static_cast<std::size_t>(input[i + 1]) << 8U);
    if (at < photo.size()) photo[at] = static_cast<std::byte>(input[i + 2]);
  }
  if (size % 3 == 1)
    photo.resize(sizeof(adam::PhotoHeader) + input[size - 1] % (photo.size() - sizeof(adam::PhotoHeader)));
  seal(photo);
  std::vector<std::byte> attachment;
  if (auto world = adam::World::open(schema(), photo, &attachment)) use(*std::move(world));
  if (auto world = adam::World::open(otherSchema(), photo)) use(*std::move(world));
  if (adam::World::open(schema(), std::as_bytes(input))) std::abort();  // o resumo não confere
  return 0;
}
