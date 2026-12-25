#include "jogo/tape_reader.hpp"

#include <algorithm>
#include <cstdint>
#include <expected>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>
#include <utility>

#include "base/error.hpp"
#include "script/script.hpp"

namespace adam {
namespace {

using Json = nlohmann::json;

Result<Input> readInput(const Json& json) {
  if (!json.is_object()) return std::unexpected(Error{"input precisa ser um objeto, como {\"right\":true}"});
  Input input;
  for (const auto& [name, value] : json.items()) {
    if (value.is_boolean()) {
      input.emplace(name, value.get<bool>());
    } else if (value.is_number()) {
      input.emplace(name, value.get<double>());
    } else {
      return std::unexpected(Error{"em input, " + name + " precisa ser true, false ou número"});
    }
  }
  return input;
}

}  // namespace

Result<Tape> Tape::read(const std::string& file, std::string_view text) {
  Tape tape;
  int number = 0;
  while (!text.empty()) {
    ++number;
    const std::string_view line = text.substr(0, text.find('\n'));
    text.remove_prefix(std::min(line.size() + 1, text.size()));
    if (line.find_first_not_of(" \t\r") == std::string_view::npos) continue;

    const Json json = Json::parse(line, nullptr, false);
    const auto fail = [&](std::string message) {
      return std::unexpected(Error{std::move(message), file, number});
    };
    if (!json.is_object())
      return fail("cada linha é um JSON, como {\"steps\":60,\"input\":{\"right\":true}}");
    for (const auto& [name, value] : json.items()) {
      if (name != "steps" && name != "input") return fail("chave desconhecida: " + name);
    }
    const auto steps = json.find("steps");
    if (steps == json.end() || !steps->is_number_unsigned() || steps->get<std::uint64_t>() == 0 ||
        steps->get<std::uint64_t>() > maxSteps - tape.steps()) {
      return fail("steps precisa ser um inteiro a partir de 1");
    }
    Segment segment{.end = tape.steps() + steps->get<std::uint64_t>(), .input = {}};
    if (const auto input = json.find("input"); input != json.end()) {
      auto read = readInput(*input);
      if (!read) return fail(std::move(read).error().message);
      segment.input = *std::move(read);
    }
    tape.segments_.push_back(std::move(segment));
  }
  return tape;
}

const Input& Tape::at(std::uint64_t frame) const {
  const auto found = std::ranges::upper_bound(segments_, frame, {}, &Segment::end);
  return found == segments_.end() ? nothing_ : found->input;
}

}  // namespace adam
