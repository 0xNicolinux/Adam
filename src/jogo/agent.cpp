#include "jogo/agent.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <expected>
#include <memory>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "base/error.hpp"
#include "estado/world.hpp"
#include "jogo/tape_reader.hpp"
#include "jogo/values.hpp"

namespace adam {
namespace {

using Json = nlohmann::json;

std::string oneLine(const Json& json) { return json.dump(-1, ' ', false, Json::error_handler_t::replace); }

// Falso se a chave está lá e não é do tipo certo.
bool take(const Json& from, const char* name, std::string& to) {
  const auto found = from.find(name);
  if (found == from.end()) return true;
  if (!found->is_string()) return false;
  to = found->get<std::string>();
  return true;
}

bool take(const Json& from, const char* name, std::optional<std::array<float, 2>>& to) {
  const auto found = from.find(name);
  if (found == from.end()) return true;
  if (!found->is_array() || found->size() != 2 || !(*found)[0].is_number() || !(*found)[1].is_number())
    return false;
  to = {(*found)[0].get<float>(), (*found)[1].get<float>()};
  return true;
}

}  // namespace

struct Order::Asked {
  Json until, get = Json::array();
  std::string list;
};

Result<Order> Order::read(std::string_view line) {
  const auto fail = [](const std::string& what) { return std::unexpected(Error{what}); };
  const Json json = Json::parse(line, nullptr, false);
  if (!json.is_object()) return fail("cada linha é um JSON, como {\"steps\":60,\"input\":{\"right\":true}}");
  constexpr std::array<std::string_view, 10> known = {"steps", "input", "until", "get",   "list",
                                                      "shot",  "save",  "press", "click", "point"};
  for (const auto& [name, value] : json.items()) {
    if (!std::ranges::contains(known, name))
      return fail("chave desconhecida: " + name +
                  ". Há steps, input, until, get, list, shot, save, press, click e point");
  }
  Order order;
  Asked asked;
  if (const auto steps = json.find("steps"); steps != json.end()) {
    if (!steps->is_number_unsigned() || steps->get<std::uint64_t>() > Tape::maxSteps)
      return fail("steps precisa ser um inteiro a partir de 0");
    order.steps = steps->get<std::uint64_t>();
  }
  if (const auto input = json.find("input"); input != json.end()) {
    auto read = readTapeInput(oneLine(*input));
    if (!read) return std::unexpected(std::move(read).error());
    order.input = *std::move(read);
  }
  asked.until = json.value("until", Json());
  if (!asked.until.is_null() && !asked.until.is_object())
    return fail("until precisa ser um objeto, como {\"state.phase\":\"won\"}");
  asked.get = json.value("get", Json::array());
  if (!asked.get.is_array() ||
      !std::ranges::all_of(asked.get, [](const Json& one) { return one.is_string(); }))
    return fail("get precisa ser uma lista de textos, como [\"state.score\"]");
  if (!take(json, "list", asked.list) || !take(json, "shot", order.shot) || !take(json, "save", order.save))
    return fail("list, shot e save são textos");
  constexpr std::array<std::string_view, 6> keys = {"", "up", "down", "left", "right", "confirm"};
  if (!take(json, "press", order.press) || !std::ranges::contains(keys, order.press))
    return fail("press é up, down, left, right ou confirm");
  if (!take(json, "click", order.click) || !take(json, "point", order.point))
    return fail("click e point são lugares da imagem, como [640,360]");
  if ((order.click || order.point || !order.press.empty()) && order.steps == 0)
    return fail("press, click e point chegam às regras no primeiro passo: steps precisa ser 1 ou mais");
  order.asked_ = std::make_shared<const Asked>(std::move(asked));
  return order;
}

Result<bool> Order::reached(const World& world) const {
  if (asked_->until.is_null()) return false;
  const auto gap = differs(world, asked_->until);
  if (!gap) return std::unexpected(gap.error());
  return gap->empty();
}

std::string Order::answer(const World& world, std::uint64_t walked) const {
  Json out = {{"frame", world.frame()}, {"steps", walked}};
  // A partida já andou: um nome errado aqui não esconde o resto da resposta. Vale o primeiro.
  const auto wrong = [&out](const Error& error) {
    if (!out.contains("error")) out["error"] = error.text();
  };
  if (!asked_->until.is_null()) {
    if (const auto done = reached(world)) {
      out["reached"] = *done;
    } else {
      wrong(done.error());
    }
  }
  for (const Json& path : asked_->get) {
    if (auto value = valueAt(world, path.get<std::string>())) {
      out["get"][path.get<std::string>()] = *std::move(value);
    } else {
      wrong(value.error());
    }
  }
  if (!asked_->list.empty()) {
    if (auto all = everyoneWith(world, asked_->list)) {
      out["list"] = *std::move(all);
    } else {
      wrong(all.error());
    }
  }
  if (!shot.empty()) out["shot"] = shot;
  if (!save.empty()) out["save"] = save;
  return oneLine(out);
}

std::string answerTo(const Error& error) { return oneLine({{"error", error.text()}}); }

}  // namespace adam
