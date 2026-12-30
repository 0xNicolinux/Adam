#include "app/navigator.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "estado/services.hpp"
#include "interface/interface.hpp"
#include "jogo/controls.hpp"
#include "jogo/game.hpp"
#include "plataforma/buttons.hpp"
#include "plataforma/window.hpp"

namespace adam {
namespace {

struct Way {
  MenuKey key;
  std::array<std::string_view, 4> buttons;
};
constexpr std::array<Way, 5> ways = {{
    {MenuKey::up, {"Up", "pad:dpup", "pad:lefty-"}},
    {MenuKey::down, {"Down", "pad:dpdown", "pad:lefty+"}},
    {MenuKey::left, {"Left", "pad:dpleft", "pad:leftx-"}},
    {MenuKey::right, {"Right", "pad:dpright", "pad:leftx+"}},
    {MenuKey::confirm, {"Return", "Keypad Enter", "Space", "pad:a"}},
}};
constexpr std::string_view mouse = "mouse:left";

bool taken(const std::string& name) {
  return name == mouse || name == "pad:leftx" || name == "pad:lefty" ||
         std::ranges::any_of(ways, [&](const Way& way) { return std::ranges::contains(way.buttons, name); });
}

bool pressed(std::string_view name) { return !name.empty() && Buttons::value(std::string(name)) > 0.5F; }

// Segurar uma direção a repete: depois de um tempo, várias vezes por segundo.
bool repeats(MenuKey key, int steps) {
  if (steps == 1) return true;
  return key != MenuKey::confirm && steps >= 24 && steps % 6 == 0;
}

}  // namespace

void writeTo(Interface& screens, Window& window) {
  for (const Buttons::Stroke& stroke : Buttons::takeStrokes()) {
    if (stroke.key.empty()) {
      screens.type(stroke.text);
    } else {
      screens.edit(stroke.key);
    }
  }
  window.write(screens.writes());
}

// O toque que trocou de tela não vale também na outra, nem no jogo. Quem segura uma direção continua com ela.
void Navigator::mutePressed(const Controls& controls) {
  held_ = {};
  const auto mute = [](std::string_view name) {
    if (pressed(name)) Buttons::mute(std::string(name));
  };
  for (const Way& way : ways) std::ranges::for_each(way.buttons, mute);
  mute(mouse);
  for (const auto& [action, control] : controls) std::ranges::for_each(control.press, mute);
}

Input Navigator::read(Game& game, Interface& screens, Window& window) {
  if (screens.front() != front_) {
    front_ = screens.front();
    mutePressed(game.controls());
  }
  const bool open = front_ != 0;
  if (open) {
    for (std::size_t i = 0; i < ways.size(); ++i) {
      held_.at(i) = std::ranges::any_of(ways.at(i).buttons, pressed) ? held_.at(i) + 1 : 0;
      if (repeats(ways.at(i).key, held_.at(i))) screens.press(ways.at(i).key);
    }
    std::optional<std::array<float, 2>> at;
    if (const auto pointer = Buttons::pointer()) {
      at = {pointer->x * window.density(), pointer->y * window.density()};
    }
    screens.point(at, pressed(mouse));
    if (Buttons::wheel() != 0) screens.scroll(Buttons::wheel());
    Buttons::forgetWheel();
  }
  writeTo(screens, window);
  window.holdPointer(!open && stateField<bool>(game.world(), "mouseHeld"));
  Input input = readInput(game.controls(), [open](const std::string& name) {
    return open && taken(name) ? 0 : Buttons::value(name);
  });
  Buttons::forgetTaps();
  for (auto& [name, value] : screens.take()) input.insert_or_assign(name, value);
  return input;
}

Interface::Hands handsOf(Game& game) {
  const auto button = [&game](const std::string& action) -> std::optional<std::string> {
    const std::vector<std::string>* const buttons = buttonsOf(game.controls(), action);
    if (buttons == nullptr) {
      if (action != "confirm") return std::nullopt;
      return Buttons::label(Buttons::padInHand() ? "pad:a" : "Return");
    }
    const auto mine = std::ranges::find_if(
        *buttons, [](const std::string& name) { return name.starts_with("pad:") == Buttons::padInHand(); });
    return mine == buttons->end() ? "" : Buttons::label(*mine);
  };
  return {.pad = Buttons::padInHand, .button = button};
}

}  // namespace adam
