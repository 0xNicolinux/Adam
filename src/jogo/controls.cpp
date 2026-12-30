#include "jogo/controls.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <expected>
#include <format>
#include <optional>
#include <string>
#include <vector>

#include "base/error.hpp"
#include "script/script.hpp"
#include "script/tables.hpp"

namespace adam {
namespace {

std::array<const std::vector<std::string>*, 4> lists(const Control& control) {
  return {&control.press, &control.minus, &control.plus, &control.axis};
}

float strongest(const std::vector<std::string>& buttons, const ButtonValue& value) {
  float out = 0;
  for (const std::string& button : buttons) {
    if (const float now = value(button); std::abs(now) > std::abs(out)) out = now;
  }
  return out;
}

bool onPad(const std::string& button) { return button.starts_with("pad:"); }

}  // namespace

Result<void> checkControls(const Controls& controls, const ButtonTest& known) {
  for (const auto& [action, control] : controls) {
    for (const auto* list : lists(control)) {
      for (const std::string& button : *list) {
        if (known(button)) continue;
        return std::unexpected(
            Error{std::format("{}: não conheço o botão {}", action, button), "controls.luau"});
      }
    }
  }
  return {};
}

Input readInput(const Controls& controls, const ButtonValue& value) {
  Input input;
  for (const auto& [action, control] : controls) {
    if (control.number) {
      const float sum =
          strongest(control.axis, value) + strongest(control.plus, value) - strongest(control.minus, value);
      // Um puxão no mouse pode passar de 1, senão ele pareceria travar.
      const bool mouse = std::ranges::any_of(
          control.axis, [](const std::string& name) { return name.starts_with("mouse:"); });
      const auto whole = static_cast<double>(sum);
      input[action] = mouse ? whole : std::clamp(whole, -1.0, 1.0);
    } else if (strongest(control.press, value) > 0.5F) {
      input[action] = true;
    }
  }
  return input;
}

bool usesButton(const Controls& controls, const std::string& button) {
  return std::ranges::any_of(controls, [&](const auto& action) {
    return std::ranges::any_of(lists(action.second),
                               [&](const auto* list) { return std::ranges::contains(*list, button); });
  });
}

std::vector<std::string>* buttonsOf(Controls& controls, const std::string& action) {
  if (const auto found = controls.find(action); found != controls.end()) {
    return found->second.number ? nullptr : &found->second.press;
  }
  const bool minus = action.ends_with('-');
  if (!minus && !action.ends_with('+')) return nullptr;
  const auto found = controls.find(action.substr(0, action.size() - 1));
  if (found == controls.end() || !found->second.number) return nullptr;
  return minus ? &found->second.minus : &found->second.plus;
}

void rebind(Controls& controls, const std::string& action, const std::string& button) {
  std::vector<std::string>* target = buttonsOf(controls, action);
  if (target == nullptr || std::ranges::contains(*target, button)) return;
  const auto same = [&](const std::string& other) { return onPad(other) == onPad(button); };
  const auto old = std::ranges::find_if(*target, same);
  const std::optional<std::string> given = old != target->end() ? std::optional(*old) : std::nullopt;
  for (auto& [name, control] : controls) {
    for (auto* list : {&control.press, &control.minus, &control.plus}) {
      const auto taken = std::ranges::find(*list, button);
      if (taken == list->end()) continue;
      if (given) {
        *taken = *given;
      } else {
        list->erase(taken);
      }
    }
  }
  std::erase_if(*target, same);
  target->push_back(button);
}

}  // namespace adam
