#include "jogo/places.hpp"
#include "jogo/values.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "base/error.hpp"
#include "estado/family.hpp"
#include "estado/schema.hpp"
#include "estado/world.hpp"

namespace adam {
namespace {

using Json = nlohmann::json;

std::string cutWord(std::string_view& path) {
  const std::string_view word = path.substr(0, path.find('.'));
  path.remove_prefix(std::min(word.size() + 1, path.size()));
  return std::string(word);
}

std::optional<EntityId> numbered(const World& world, std::string_view word) {
  std::uint32_t slot = 0;
  const char* const end = word.data() + word.size();
  const auto read = std::from_chars(word.data() + 1, end, slot);
  if (read.ec != std::errc{} || read.ptr != end) return std::nullopt;
  std::vector<EntityId> all;
  world.each(0, all);
  const auto found = std::ranges::find(all, slot, &EntityId::slot);
  return found == all.end() ? std::nullopt : std::optional(*found);
}

// Float tem sete casas: sem arredondar, 0.1 sairia 0.10000000149.
double tidy(float value) {
  std::string text = std::format("{}", value);
  double out = 0;
  std::from_chars(text.data(), text.data() + text.size(), out);
  return out;
}

Json jsonOf(const World& world, EntityId id, std::uint32_t field) {
  switch (world.schema().key(field).type) {
    case FieldType::number:
      return world.read<double>(id, field);
    case FieldType::boolean:
      return world.read<bool>(id, field);
    case FieldType::vector: {
      const Vec3 v = world.read<Vec3>(id, field);
      return {tidy(v.x), tidy(v.y), tidy(v.z)};
    }
    case FieldType::entity: {
      const auto other = world.read<EntityId>(id, field);
      return world.alive(other) ? Json(nameOf(world, other)) : Json(nullptr);
    }
    case FieldType::text:
      break;
  }
  return std::string(world.text(world.read<TextId>(id, field)));
}

std::string written(const Json& json) { return json.dump(-1, ' ', false, Json::error_handler_t::replace); }

// Um número escrito à mão não tem todas as casas do que saiu de uma conta.
bool same(const Json& now, const Json& wanted) {
  if (!now.is_number() || !wanted.is_number()) {
    if (!now.is_array() || !wanted.is_array() || now.size() != wanted.size()) return now == wanted;
    return std::ranges::equal(now, wanted, same);
  }
  const auto a = now.get<double>();
  const auto b = wanted.get<double>();
  return std::abs(a - b) <= 1e-4 * std::max(1.0, std::abs(b));
}

Result<bool> holds(const Json& now, const std::string& sign, const Json& wanted) {
  if (sign == "!=") return !same(now, wanted);
  if (sign != ">" && sign != ">=" && sign != "<" && sign != "<=") {
    return std::unexpected(Error{"não conheço a comparação " + sign + ": há >, >=, <, <= e !="});
  }
  if (!now.is_number() || !wanted.is_number()) return std::unexpected(Error{sign + " só compara números"});
  const double gap = now.get<double>() - wanted.get<double>();
  if (sign[0] == '>') return gap > 0 || (sign.size() == 2 && same(now, wanted));
  return gap < 0 || (sign.size() == 2 && same(now, wanted));
}

}  // namespace

std::optional<EntityId> findObject(const World& world, std::string_view word) {
  if (word == "state") return world.state();
  return word.starts_with('#') ? numbered(world, word) : findPiece(world, word, std::nullopt);
}

std::string nameOf(const World& world, EntityId id) {
  if (id == world.state()) return "state";
  const auto piece = world.schema().component("piece");
  const auto called = world.schema().field("called");
  if (piece && called && world.has(id, *piece)) {
    const std::string_view name = world.text(world.read<TextId>(id, *called));
    if (!name.empty()) return std::string(name);
  }
  return std::format("#{}", id.slot);
}

Result<Json> valueAt(const World& world, std::string_view path) {
  const std::string whole(path);
  const std::string first = cutWord(path);
  const auto fail = [&](const std::string& what) { return std::unexpected(Error{whole + ": " + what}); };
  std::optional<EntityId> at = findObject(world, first);
  if (!at) return fail("não achei o objeto " + first);
  while (true) {
    const std::string name = cutWord(path);
    if (name.empty()) return fail("falta o campo, como em " + first + ".at");
    const auto field = world.schema().field(name);
    if (!field) return fail("não existe o campo " + name);
    const FieldKey key = world.schema().key(*field);
    if (!world.has(*at, key.component))
      return fail("o objeto não tem " + world.schema().components()[key.component]);
    Json value = jsonOf(world, *at, *field);
    if (path.empty()) return value;
    if (key.type == FieldType::vector) {
      const std::string axis = cutWord(path);
      if (axis.size() != 1 || axis < "x" || axis > "z" || !path.empty())
        return fail("de um vetor se lê x, y ou z");
      return value.at(static_cast<std::size_t>(axis[0] - 'x'));
    }
    if (key.type != FieldType::entity) return fail(name + " não tem partes");
    at = world.read<EntityId>(*at, *field);
    if (!world.alive(*at)) return Json(nullptr);
  }
}

std::vector<Listed> listed(const World& world, EntityId id) {
  std::vector<Listed> out;
  const Schema& schema = world.schema();
  for (std::uint32_t component = 0; component < schema.components().size(); ++component) {
    if (!world.has(id, component)) continue;
    Listed& own = out.emplace_back(schema.components()[component]);
    for (std::uint32_t field = 0; field < schema.fields().size(); ++field) {
      if (schema.fields()[field].component != component) continue;
      own.fields.emplace_back(schema.fields()[field].name, written(jsonOf(world, id, field)));
    }
  }
  return out;
}

Result<Json> everyoneWith(const World& world, const std::string& component) {
  const Schema& schema = world.schema();
  const auto number = schema.component(component);
  if (!number) return std::unexpected(Error{"não existe o componente " + component});
  std::vector<EntityId> ids;
  world.each(World::bit(*number), ids);
  Json out = Json::array();
  for (const EntityId id : ids) {
    Json one = {{"id", std::format("#{}", id.slot)}};
    if (std::string name = nameOf(world, id); !name.starts_with('#')) one["called"] = std::move(name);
    for (std::uint32_t field = 0; field < schema.fields().size(); ++field) {
      if (schema.fields()[field].component == *number)
        one[schema.fields()[field].name] = jsonOf(world, id, field);
    }
    out.push_back(std::move(one));
  }
  return out;
}

Result<std::string> differs(const World& world, const Json& wanted) {
  for (const auto& [path, value] : wanted.items()) {
    const auto now = valueAt(world, path);
    if (!now) return std::unexpected(now.error());
    if (!value.is_object()) {
      if (!same(*now, value)) return std::format("{} é {}, e não {}", path, written(*now), written(value));
      continue;
    }
    for (const auto& [sign, limit] : value.items()) {
      const auto good = holds(*now, sign, limit);
      if (!good) return std::unexpected(Error{path + ": " + good.error().message});
      if (!*good) return std::format("{} é {}, e não {} {}", path, written(*now), sign, written(limit));
    }
  }
  return std::string();
}

}  // namespace adam
