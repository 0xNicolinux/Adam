#include "jogo/tape_reader.hpp"

#include <algorithm>
#include <cstdint>
#include <expected>
#include <format>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>
#include <utility>

#include "base/error.hpp"
#include "estado/world.hpp"
#include "jogo/values.hpp"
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
    } else if (value.is_string()) {
      input.emplace(name, value.get<std::string>());
    } else {
      return std::unexpected(Error{"em input, " + name + " precisa ser true, false, número ou texto"});
    }
  }
  return input;
}

}  // namespace

Result<Input> readTapeInput(std::string_view text) { return readInput(Json::parse(text, nullptr, false)); }

Result<std::string> Tape::unmet(const World& world) const {
  for (const Expected& one : expected_) {
    if (one.frame != world.frame()) continue;
    const auto gap = differs(world, Json::parse(one.wanted));
    if (!gap) return std::unexpected(Error{gap.error().message, file_, one.line});
    if (!gap->empty()) return std::format("{}:{}: {}", file_, one.line, *gap);
  }
  return std::string();
}

Result<Tape> Tape::read(const std::string& file, std::string_view text) {
  Tape tape;
  tape.file_ = file;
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
      if (name != "steps" && name != "input" && name != "expect") return fail("chave desconhecida: " + name);
    }
    if (const auto expect = json.find("expect"); expect != json.end()) {
      if (json.size() != 1 || !expect->is_object())
        return fail("expect fica sozinho na linha, como {\"expect\":{\"state.score\":3}}");
      tape.expected_.push_back({.frame = tape.steps(), .line = number, .wanted = expect->dump()});
      continue;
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
