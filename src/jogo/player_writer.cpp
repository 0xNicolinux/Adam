#include <cstdint>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>
#include <type_traits>
#include <variant>

#include "estado/schema.hpp"
#include "estado/world.hpp"
#include "jogo/player.hpp"

namespace adam {
namespace {

using Json = nlohmann::json;

// Chama visit(nome, número do campo) para cada campo de kept e de options.
template <class Visit>
void eachKept(const World& world, Visit visit) {
  const Schema& schema = world.schema();
  for (const std::string_view name : {"kept", "options"}) {
    const auto component = schema.component(name);
    if (!component || !world.has(world.state(), *component)) continue;
    for (std::uint32_t i = 0; i < schema.fields().size(); ++i) {
      if (schema.fields()[i].component == *component) visit(schema.fields()[i].name, i);
    }
  }
}

}  // namespace

std::string writePlayer(const PlayerData& data) {
  Json fields = Json::object();
  for (const auto& [name, value] : data.fields) {
    std::visit(
        [&](const auto& v) {
          using T = std::remove_cvref_t<decltype(v)>;
          if constexpr (std::is_same_v<T, Vec3>) {
            fields[name] = {v.x, v.y, v.z};
          } else if constexpr (!std::is_same_v<T, EntityId>) {
            fields[name] = v;
          }
        },
        value);
  }
  const Json all = {{"fields", fields}, {"buttons", data.buttons}};
  // Um texto que não é UTF-8 válido perde só a parte ruim.
  return all.dump(2, ' ', false, Json::error_handler_t::replace) + "\n";
}

void collectPlayer(const World& world, PlayerData& data) {
  const EntityId id = world.state();
  eachKept(world, [&](const std::string& name, std::uint32_t field) {
    switch (world.schema().key(field).type) {
      case FieldType::number:
        data.fields[name] = world.read<double>(id, field);
        break;
      case FieldType::boolean:
        data.fields[name] = world.read<bool>(id, field);
        break;
      case FieldType::vector:
        data.fields[name] = world.read<Vec3>(id, field);
        break;
      case FieldType::text:
        data.fields[name] = std::string(world.text(world.read<TextId>(id, field)));
        break;
      case FieldType::entity:
        break;  // só vale dentro da partida
    }
  });
}

void applyPlayer(const PlayerData& data, World& world) {
  const EntityId id = world.state();
  eachKept(world, [&](const std::string& name, std::uint32_t field) {
    const auto found = data.fields.find(name);
    if (found == data.fields.end()) return;
    const FieldType type = world.schema().key(field).type;
    if (static_cast<FieldType>(found->second.index()) != type) return;
    std::visit(
        [&](const auto& v) {
          using T = std::remove_cvref_t<decltype(v)>;
          if constexpr (std::is_same_v<T, std::string>) {
            if (const auto text = world.text(v)) world.write(id, field, *text);
          } else {
            world.write(id, field, v);
          }
        },
        found->second);
  });
}

}  // namespace adam
