#include <cstddef>
#include <expected>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/error.hpp"
#include "estado/schema.hpp"
#include "jogo/player.hpp"

namespace adam {
namespace {

using Json = nlohmann::json;

std::optional<Value> readValue(const Json& json) {
  if (json.is_number()) return json.get<double>();
  if (json.is_boolean()) return json.get<bool>();
  if (json.is_string()) return json.get<std::string>();
  if (!json.is_array() || json.size() != 3) return std::nullopt;
  Vec3 v;
  float* const parts[] = {&v.x, &v.y, &v.z};
  for (std::size_t i = 0; i < 3; ++i) {
    if (!json[i].is_number()) return std::nullopt;
    *parts[i] = json[i].get<float>();
  }
  return v;
}

std::optional<std::vector<std::string>> readNames(const Json& json) {
  if (!json.is_array()) return std::nullopt;
  std::vector<std::string> out;
  for (const Json& name : json) {
    if (!name.is_string()) return std::nullopt;
    out.push_back(name.get<std::string>());
  }
  return out;
}

}  // namespace

Result<PlayerData> readPlayer(const std::string& file, std::string_view text) {
  const auto wrong = [&] { return std::unexpected(Error{"os dados guardados estão estragados", file}); };
  const Json json = Json::parse(text, nullptr, false);
  if (!json.is_object()) return wrong();
  PlayerData out;
  if (const auto fields = json.find("fields"); fields != json.end()) {
    if (!fields->is_object()) return wrong();
    for (const auto& [name, value] : fields->items()) {
      auto read = readValue(value);
      if (!read) return wrong();
      out.fields.emplace(name, *std::move(read));
    }
  }
  if (const auto buttons = json.find("buttons"); buttons != json.end()) {
    if (!buttons->is_object()) return wrong();
    for (const auto& [action, names] : buttons->items()) {
      auto read = readNames(names);
      if (!read) return wrong();
      out.buttons.emplace(action, *std::move(read));
    }
  }
  return out;
}

}  // namespace adam
