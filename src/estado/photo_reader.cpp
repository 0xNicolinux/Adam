#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "base/error.hpp"
#include "base/hash.hpp"
#include "estado/photo_format.hpp"
#include "estado/schema.hpp"
#include "estado/world.hpp"

namespace adam {

// Lê sem confiar em nada: um arquivo estragado ou malicioso vira erro, nunca memória errada.
struct World::Loader {
  World& world;
  std::span<const std::byte> rest;

  [[nodiscard]] bool take(void* target, std::size_t size) {
    if (rest.size() < size) return false;
    if (size > 0) std::memcpy(target, rest.data(), size);
    rest = rest.subspan(size);
    return true;
  }

  template <class T>
  [[nodiscard]] bool list(std::vector<T>& target, std::size_t count) {
    if (rest.size() / sizeof(T) < count) return false;
    target.resize(count);
    return take(target.data(), count * sizeof(T));
  }

  [[nodiscard]] std::optional<std::uint32_t> count(std::size_t limit) {
    std::uint32_t value = 0;
    if (!take(&value, sizeof(value)) || value > limit) return std::nullopt;
    return value;
  }

  [[nodiscard]] bool entities() {
    const auto slots = count(maxEntities);
    if (!slots || !list(world.generations_, *slots) || !list(world.masks_, *slots)) return false;
    world.dyingFlags_.assign(*slots, 0);
    const std::size_t components = world.schema_.components().size();
    const std::uint64_t known = components == Schema::maxComponents ? ~0ULL : (1ULL << components) - 1;
    std::size_t dead = 0;
    for (std::size_t slot = 0; slot < *slots; ++slot) {
      const bool alive = world.generations_[slot] % 2 == 1;
      dead += alive ? 0 : 1;
      if ((world.masks_[slot] & ~known) != 0 || (!alive && world.masks_[slot] != 0)) return false;
    }
    // Cada lugar vazio aparece uma vez na lista de livres, e nenhum outro aparece.
    const auto freeCount = count(*slots);
    if (!freeCount || *freeCount != dead || !list(world.free_, *freeCount)) return false;
    std::vector<bool> seen(*slots);
    for (const std::uint32_t slot : world.free_) {
      if (slot >= *slots || world.generations_[slot] % 2 == 1 || seen[slot]) return false;
      seen[slot] = true;
    }
    if (*slots == 0 || world.generations_[0] % 2 == 0) return false;
    const auto state = world.schema_.component(Schema::stateName);
    return !state || (world.masks_[0] & bit(*state)) != 0;
  }

  [[nodiscard]] bool texts() {
    const auto total = count(maxTexts);
    if (!total || *total == 0) return false;
    world.texts_.clear();
    world.textIndex_.clear();
    for (std::uint32_t i = 0; i < *total; ++i) {
      const auto size = count(rest.size());
      if (!size) return false;
      std::string text(*size, '\0');
      if (!take(text.data(), *size)) return false;
      if (!world.textIndex_.emplace(text, i).second) return false;
      world.texts_.push_back(std::move(text));
    }
    return world.texts_.front().empty();
  }

  [[nodiscard]] bool columns() {
    const std::vector<Field>& fields = world.schema_.fields();
    for (std::uint32_t i = 0; i < fields.size(); ++i) {
      const std::size_t size = typeSize(fields[i].type());
      const auto bytes = count(world.masks_.size() * size);
      if (!bytes || *bytes % size != 0 || !list(world.columns_[i], *bytes)) return false;
      const std::uint64_t owner = bit(fields[i].component);
      for (std::size_t slot = *bytes / size; slot < world.masks_.size(); ++slot) {
        if ((world.masks_[slot] & owner) != 0) return false;
      }
      if (!values(world.columns_[i], fields[i].type())) return false;
    }
    return true;
  }

  // O anexo é o fim do arquivo.
  [[nodiscard]] bool tail(std::vector<std::byte>* attachment) {
    const auto hits = count(maxHits);
    if (!hits || !list(world.hits_, *hits)) return false;
    const auto size = count(rest.size());
    if (!size || *size != rest.size()) return false;
    if (attachment != nullptr) attachment->assign(rest.begin(), rest.end());
    return true;
  }

  // Tipos em que nem todo valor de memória é válido.
  [[nodiscard]] bool values(const std::vector<std::byte>& column, FieldType type) const {
    if (type == FieldType::boolean) {
      return std::ranges::all_of(column, [](std::byte b) { return b <= std::byte{1}; });
    }
    if (type != FieldType::text) return true;
    for (std::size_t at = 0; at < column.size(); at += sizeof(TextId)) {
      TextId id;
      std::memcpy(&id, &column[at], sizeof(id));
      if (id.index >= world.texts_.size()) return false;
    }
    return true;
  }
};

Result<World> World::open(Schema schema, std::span<const std::byte> photo,
                          std::vector<std::byte>* attachment) {
  PhotoHeader header;
  if (photo.size() < sizeof(header)) return std::unexpected(Error{"a foto está incompleta"});
  std::memcpy(&header, photo.data(), sizeof(header));
  if (header.magic != PhotoHeader::expectedMagic)
    return std::unexpected(Error{"isto não é uma foto da Adam"});
  if (header.version != PhotoHeader::expectedVersion) {
    return std::unexpected(Error{"a foto é de outra versão da Adam"});
  }
  if (header.schema != schema.hash()) {
    return std::unexpected(Error{"os componentes do jogo mudaram desde que a foto foi tirada"});
  }
  const auto body = photo.subspan(sizeof(header));
  if (header.body != hashBytes(body)) return std::unexpected(Error{"a foto está estragada"});

  World world(std::move(schema));
  Loader loader{.world = world, .rest = body};
  if (!loader.take(&world.frame_, sizeof(world.frame_)) ||
      !loader.take(&world.random_.state, sizeof(world.random_.state)) || !loader.entities() ||
      !loader.texts() || !loader.columns() || !loader.tail(attachment)) {
    return std::unexpected(Error{"a foto está estragada"});
  }
  return world;
}

}  // namespace adam
