#include "plataforma/buttons.hpp"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_keycode.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_scancode.h>
#include <SDL3/SDL_timer.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace adam {
namespace {

constexpr float deadZone = 0.2F;  // a alavanca parada nunca marca zero certo
constexpr std::string_view padMark = "pad:";
constexpr std::array<std::pair<std::string_view, int>, 3> mouseButtons = {
    {{"mouse:left", SDL_BUTTON_LEFT},
     {"mouse:middle", SDL_BUTTON_MIDDLE},
     {"mouse:right", SDL_BUTTON_RIGHT}}};

constexpr std::array<std::pair<SDL_GamepadButtonLabel, const char*>, 8> faces = {
    {{SDL_GAMEPAD_BUTTON_LABEL_A, "A"},
     {SDL_GAMEPAD_BUTTON_LABEL_B, "B"},
     {SDL_GAMEPAD_BUTTON_LABEL_X, "X"},
     {SDL_GAMEPAD_BUTTON_LABEL_Y, "Y"},
     {SDL_GAMEPAD_BUTTON_LABEL_CROSS, "×"},
     {SDL_GAMEPAD_BUTTON_LABEL_CIRCLE, "○"},
     {SDL_GAMEPAD_BUTTON_LABEL_SQUARE, "□"},
     {SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE, "△"}}};
constexpr std::array<std::pair<std::string_view, const char*>, 8> others = {{{"Return", "Enter"},
                                                                             {"Escape", "Esc"},
                                                                             {"pad:leftshoulder", "LB"},
                                                                             {"pad:rightshoulder", "RB"},
                                                                             {"pad:lefttrigger", "LT"},
                                                                             {"pad:righttrigger", "RT"},
                                                                             {"pad:start", "Start"},
                                                                             {"pad:back", "Select"}}};

constexpr std::string_view wheelUp = "mouse:wheelup", wheelDown = "mouse:wheeldown";
constexpr float moveUnit = 25;
// As que editam, e as que continuam valendo para o jogo enquanto se escreve.
constexpr std::array<std::string_view, 6> editing = {"Backspace", "Delete", "Left", "Right", "Home", "End"};
constexpr std::array<std::string_view, 5> passing = {"Up", "Down", "Return", "Escape", "Tab"};

bool passes(const std::string& name) {
  return name.contains(':') || std::ranges::contains(passing, name) ||
         (name.size() > 1 && name.front() == 'F' && name[1] >= '1' && name[1] <= '9');
}

struct Axis {
  SDL_GamepadAxis axis;
  int half = 0;  // -1 ou 1; 0 é o eixo inteiro
};
struct MouseMove {
  bool across;
};
struct MouseWheel {};
struct MouseButton {
  int number;
};
using Place =
    std::variant<std::monostate, SDL_Scancode, SDL_GamepadButton, Axis, MouseButton, MouseMove, MouseWheel>;

enum class Device : std::uint8_t { keys, mouse, pad };

struct State {
  std::vector<SDL_Gamepad*> pads;
  std::set<std::string> taps, muted;
  std::optional<std::string> last;
  std::optional<Buttons::Pointer> pointer;
  std::vector<Buttons::Stroke> strokes;
  Buttons::Pointer moved;
  float wheel = 0;
  bool writing = false;
  Device device = Device::keys;
  Buttons::Rumble shaking;
  std::uint64_t shookAt = 0;
};

// Só existe uma janela, e o SDL também guarda o teclado assim.
State& state() {
  static State only;
  return only;
}

Place placeOf(const std::string& name) {
  for (const auto& [known, number] : mouseButtons) {
    if (name == known) return MouseButton{number};
  }
  if (name == "mouse:x" || name == "mouse:y") return MouseMove{name.back() == 'x'};
  if (name == wheelUp || name == wheelDown) return MouseWheel{};
  if (!name.starts_with(padMark)) {
    const SDL_Scancode code = SDL_GetScancodeFromName(name.c_str());
    return code == SDL_SCANCODE_UNKNOWN ? Place{} : code;
  }
  std::string rest = name.substr(padMark.size());
  const auto button = SDL_GetGamepadButtonFromString(rest.c_str());
  if (button != SDL_GAMEPAD_BUTTON_INVALID) return button;
  int half = 0;
  if (rest.ends_with('-') || rest.ends_with('+')) {
    half = rest.back() == '-' ? -1 : 1;
    rest.pop_back();
  }
  const auto axis = SDL_GetGamepadAxisFromString(rest.c_str());
  if (axis == SDL_GAMEPAD_AXIS_INVALID) return {};
  return Axis{.axis = axis, .half = half};
}

float axisValue(SDL_Gamepad* pad, Axis axis) {
  const float raw = std::max(static_cast<float>(SDL_GetGamepadAxis(pad, axis.axis)) / 32767, -1.0F);
  const float size = std::max((std::abs(raw) - deadZone) / (1 - deadZone), 0.0F);
  const float value = std::copysign(size, raw);
  return axis.half == 0 ? value : std::max(value * static_cast<float>(axis.half), 0.0F);
}

float rawValue(const Place& place) {
  if (const auto* key = std::get_if<SDL_Scancode>(&place)) return SDL_GetKeyboardState(nullptr)[*key] ? 1 : 0;
  if (const auto* mouse = std::get_if<MouseButton>(&place)) {
    return (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_MASK(mouse->number)) != 0 ? 1 : 0;
  }
  if (const auto* move = std::get_if<MouseMove>(&place))
    return (move->across ? state().moved.x : state().moved.y) / moveUnit;
  float out = 0;
  for (SDL_Gamepad* pad : state().pads) {
    float now = 0;
    if (const auto* button = std::get_if<SDL_GamepadButton>(&place)) {
      now = SDL_GetGamepadButton(pad, *button) ? 1 : 0;
    } else if (const auto* axis = std::get_if<Axis>(&place)) {
      now = axisValue(pad, *axis);
    }
    if (std::abs(now) > std::abs(out)) out = now;
  }
  return out;
}

void tap(std::string name, Device device) {
  State& now = state();
  now.device = device;
  now.last = name;
  now.taps.insert(std::move(name));
}

void press(const SDL_GamepadAxisEvent& event) {
  if (std::abs(static_cast<int>(event.value)) < 20000) return;
  const char* const name = SDL_GetGamepadStringForAxis(static_cast<SDL_GamepadAxis>(event.axis));
  if (name == nullptr) return;
  // Os gatilhos só têm um lado, e a pessoa os vê como botões.
  const bool trigger =
      event.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || event.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
  state().device = Device::pad;
  state().last = std::string(padMark) + name + (trigger ? "" : event.value < 0 ? "-" : "+");
}

}  // namespace

bool Buttons::known(const std::string& name) { return placeOf(name).index() != 0; }

float Buttons::value(const std::string& name) {
  const State& now = state();
  if (now.muted.contains(name) || (now.writing && !passes(name))) return 0;
  return now.taps.contains(name) ? 1 : rawValue(placeOf(name));
}

void Buttons::forgetTaps() {
  state().taps.clear();
  state().moved = {};
  state().wheel = 0;
  state().last.reset();
}

bool Buttons::held(const std::string& name) {
  return state().taps.contains(name) || rawValue(placeOf(name)) > 0.5F;
}

float Buttons::wheel() { return state().wheel; }
void Buttons::forgetWheel() {
  state().wheel = 0;
  state().taps.erase(std::string(wheelUp));
  state().taps.erase(std::string(wheelDown));
}

std::vector<Buttons::Stroke> Buttons::takeStrokes() { return std::exchange(state().strokes, {}); }

void Buttons::write(bool wanted) {
  if (std::exchange(state().writing, wanted) != wanted) state().strokes.clear();
}

void Buttons::mute(const std::string& name) {
  state().taps.erase(name);
  state().muted.insert(name);
}

std::string Buttons::label(const std::string& name) {
  const auto known = std::ranges::find(others, name, &std::pair<std::string_view, const char*>::first);
  if (known != others.end()) return known->second;
  const Place place = placeOf(name);
  if (const auto* key = std::get_if<SDL_Scancode>(&place)) {
    const std::string own = SDL_GetKeyName(SDL_GetKeyFromScancode(*key, SDL_KMOD_NONE, false));
    return own.empty() ? name : own;
  }
  if (const auto* button = std::get_if<SDL_GamepadButton>(&place)) {
    const auto& pads = state().pads;
    const auto written = pads.empty() ? SDL_GetGamepadButtonLabelForType(SDL_GAMEPAD_TYPE_STANDARD, *button)
                                      : SDL_GetGamepadButtonLabel(pads.back(), *button);
    const auto face =
        std::ranges::find(faces, written, &std::pair<SDL_GamepadButtonLabel, const char*>::first);
    if (face != faces.end()) return face->second;
  }
  return name.substr(name.find(':') + 1);
}

std::optional<std::string> Buttons::pressed() { return state().last; }

bool Buttons::padInHand() { return state().device == Device::pad; }

std::optional<Buttons::Pointer> Buttons::pointer() {
  return state().device == Device::mouse ? state().pointer : std::nullopt;
}

void Buttons::rumble(const Rumble& wanted) {
  constexpr std::uint32_t lasts = 300;
  State& now = state();
  const std::uint64_t time = SDL_GetTicks();
  if (wanted == now.shaking && (wanted == Rumble{} || time - now.shookAt < lasts / 2)) return;
  const auto level = [](float strength) {
    return static_cast<std::uint16_t>(std::clamp(strength, 0.0F, 1.0F) * 65535);
  };
  const bool triggers = wanted.triggers > 0 || now.shaking.triggers > 0;
  for (SDL_Gamepad* pad : now.pads) {
    SDL_RumbleGamepad(pad, level(wanted.heavy), level(wanted.fine), lasts);
    if (triggers) SDL_RumbleGamepadTriggers(pad, level(wanted.triggers), level(wanted.triggers), lasts);
  }
  now.shaking = wanted;
  now.shookAt = time;
}

void Buttons::handle(const SDL_Event& event) {
  State& now = state();
  switch (event.type) {
    case SDL_EVENT_KEY_DOWN:
      if (const std::string name = SDL_GetScancodeName(event.key.scancode);
          !event.key.repeat || now.writing) {
        if (now.writing && std::ranges::contains(editing, name)) now.strokes.push_back({.key = name});
        if (!event.key.repeat) tap(name, Device::keys);
      }
      break;
    case SDL_EVENT_TEXT_INPUT:
      if (now.writing) now.strokes.push_back({.text = event.text.text});
      break;
    case SDL_EVENT_MOUSE_WHEEL:
      now.wheel += event.wheel.y;
      if (event.wheel.y != 0) tap(std::string(event.wheel.y > 0 ? wheelUp : wheelDown), Device::mouse);
      break;
    case SDL_EVENT_MOUSE_MOTION:
      now.device = Device::mouse;
      now.pointer = {.x = event.motion.x, .y = event.motion.y};
      now.moved.x += event.motion.xrel;
      now.moved.y += event.motion.yrel;
      break;
    case SDL_EVENT_WINDOW_MOUSE_LEAVE:
      now.pointer.reset();
      break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
      now.pointer = {.x = event.button.x, .y = event.button.y};
      for (const auto& [name, number] : mouseButtons) {
        if (number == event.button.button) tap(std::string(name), Device::mouse);
      }
      break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN: {
      const char* const name =
          SDL_GetGamepadStringForButton(static_cast<SDL_GamepadButton>(event.gbutton.button));
      if (name != nullptr) tap(std::string(padMark) + name, Device::pad);
      break;
    }
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
      press(event.gaxis);
      break;
    case SDL_EVENT_GAMEPAD_ADDED:
      if (SDL_Gamepad* const pad = SDL_OpenGamepad(event.gdevice.which)) now.pads.push_back(pad);
      break;
    case SDL_EVENT_GAMEPAD_REMOVED:
      std::erase_if(now.pads, [&](SDL_Gamepad* pad) {
        if (SDL_GetGamepadID(pad) != event.gdevice.which) return false;
        SDL_CloseGamepad(pad);
        return true;
      });
      break;
    default:
      break;
  }
}

void Buttons::settle() {
  std::erase_if(state().muted, [](const std::string& name) { return rawValue(placeOf(name)) == 0; });
}

void Buttons::close() {
  for (SDL_Gamepad* pad : state().pads) SDL_CloseGamepad(pad);
  state() = {};
}

}  // namespace adam
