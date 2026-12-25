#include "estado/world.hpp"

#include <bit>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "estado/schema.hpp"

namespace adam {

World::World(Schema schema) : schema_(std::move(schema)), columns_(schema_.fields().size()) {
  const auto component = schema_.component(Schema::stateName);
  const auto id = spawn();
  if (id && component) add(*id, *component);
}

std::optional<EntityId> World::spawn() {
  std::uint32_t slot = 0;
  if (!free_.empty()) {
    slot = free_.back();
    free_.pop_back();
  } else {
    if (generations_.size() >= maxEntities) return std::nullopt;
    slot = static_cast<std::uint32_t>(generations_.size());
    generations_.push_back(0);
    masks_.push_back(0);
    dyingFlags_.push_back(0);
  }
  return EntityId{.slot = slot, .generation = ++generations_[slot]};
}

void World::destroy(EntityId id) {
  if (dyingFlags_[id.slot] == 0) dying_.push_back(id.slot);
  dyingFlags_[id.slot] = 1;
}

void World::add(EntityId id, std::uint32_t component) {
  const std::uint64_t missing = schema_.withNeeds(component) & ~masks_[id.slot] & ~bit(component);
  if (missing != 0) add(id, static_cast<std::uint32_t>(std::countr_zero(missing)));
  masks_[id.slot] |= bit(component);
  const std::vector<Field>& fields = schema_.fields();
  for (std::uint32_t i = 0; i < fields.size(); ++i) {
    if (fields[i].component != component) continue;
    const std::size_t end = (id.slot + std::size_t{1}) * typeSize(fields[i].type());
    if (columns_[i].size() < end) columns_[i].resize(end);
    std::visit(
        [&]<class T>(const T& value) {
          if constexpr (std::is_same_v<T, std::string>) {
            write(id, i, text(value).value_or(TextId{}));
          } else {
            write(id, i, value);
          }
        },
        fields[i].initial);
  }
}

void World::each(std::uint64_t mask, std::vector<EntityId>& out) const {
  out.clear();
  for (std::uint32_t slot = 0; slot < masks_.size(); ++slot) {
    if ((masks_[slot] & mask) == mask && generations_[slot] % 2 == 1 && dyingFlags_[slot] == 0) {
      out.push_back({.slot = slot, .generation = generations_[slot]});
    }
  }
}

std::optional<TextId> World::text(std::string_view value) {
  if (const auto found = textIndex_.find(value); found != textIndex_.end()) return TextId{found->second};
  if (texts_.size() >= maxTexts) return std::nullopt;
  const auto index = static_cast<std::uint32_t>(texts_.size());
  texts_.emplace_back(value);
  textIndex_.emplace(value, index);
  return TextId{index};
}

void World::endStep() {
  for (const std::uint32_t slot : dying_) {
    ++generations_[slot];
    masks_[slot] = 0;
    dyingFlags_[slot] = 0;
    free_.push_back(slot);
  }
  dying_.clear();
  ++frame_;
}

}  // namespace adam
