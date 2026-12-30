#include "estado/world.hpp"

#include <algorithm>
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
    (void)set(id, i, fields[i].initial);
  }
}

bool World::set(EntityId id, std::uint32_t field, const Value& value) {
  return std::visit(
      [&]<class T>(const T& plain) {
        if constexpr (std::is_same_v<T, std::string>) {
          const auto known = text(plain);
          write(id, field, known.value_or(TextId{}));
          return known.has_value();
        } else {
          write(id, field, plain);
          return true;
        }
      },
      value);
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
  if (value.size() > maxTextBytes - textBytes_) return std::nullopt;
  textBytes_ += value.size();
  if (!freeTexts_.empty()) {
    const std::uint32_t index = *freeTexts_.begin();
    freeTexts_.erase(freeTexts_.begin());
    texts_[index] = value;
    textIndex_.emplace(value, index);
    return TextId{index};
  }
  if (texts_.size() >= maxTexts) return std::nullopt;
  const auto index = static_cast<std::uint32_t>(texts_.size());
  texts_.emplace_back(value);
  textIndex_.emplace(value, index);
  return TextId{index};
}

void World::removeLeaving() {
  for (const std::uint32_t slot : dying_) {
    ++generations_[slot];
    masks_[slot] = 0;
    dyingFlags_[slot] = 0;
    free_.push_back(slot);
  }
  dying_.clear();
}

void World::sweepTexts() {
  std::vector<bool> used(texts_.size());
  used[0] = true;
  const std::vector<Field>& fields = schema_.fields();
  for (std::uint32_t i = 0; i < fields.size(); ++i) {
    if (fields[i].type() != FieldType::text) continue;
    const std::size_t slots = std::min(columns_[i].size() / sizeof(TextId), masks_.size());
    for (std::uint32_t slot = 0; slot < slots; ++slot) {
      const TextId id = read<TextId>({.slot = slot}, i);
      // Um campo de quem não tem mais o componente não conta, mas o número precisa continuar valendo.
      if ((masks_[slot] & bit(fields[i].component)) != 0) {
        used[id.index] = true;
      } else {
        write({.slot = slot}, i, TextId{});
      }
    }
  }
  for (std::uint32_t i = 0; i < texts_.size(); ++i) {
    if (used[i] || texts_[i].empty()) continue;
    textIndex_.erase(texts_[i]);
    textBytes_ -= texts_[i].size();
    texts_[i] = std::string();  // clear() ficaria com a memória
    freeTexts_.insert(i);
  }
}

void World::endStep() {
  removeLeaving();
  // Uma vez por segundo, logo antes da foto que a janela guarda, ou se estiverem acabando: um texto novo a
  // cada passo faria dela dezenas de MB. Só depende do estado: a partida continua igual.
  const std::size_t held = texts_.size() - freeTexts_.size();
  if ((frame_ % 60 == 59 && held > 1024) || held > std::size_t{maxTexts} * 3 / 4 ||
      textBytes_ > maxTextBytes / 4)
    sweepTexts();
  ++frame_;
}

}  // namespace adam
