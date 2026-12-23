#include "input.hpp"
#include <algorithm>
#include <cmath>

namespace adam {
namespace {
struct Key {
  SDL_Scancode code;
  const char *name;
};
constexpr Key keys[] = {
    {SDL_SCANCODE_W, "up"},           {SDL_SCANCODE_UP, "up"},
    {SDL_SCANCODE_S, "down"},         {SDL_SCANCODE_DOWN, "down"},
    {SDL_SCANCODE_A, "left"},         {SDL_SCANCODE_LEFT, "left"},
    {SDL_SCANCODE_D, "right"},        {SDL_SCANCODE_RIGHT, "right"},
    {SDL_SCANCODE_SPACE, "action"},   {SDL_SCANCODE_E, "secondary"},
    {SDL_SCANCODE_LSHIFT, "boost"},   {SDL_SCANCODE_RSHIFT, "boost"},
    {SDL_SCANCODE_M, "mode"},         {SDL_SCANCODE_RETURN, "start"},
    {SDL_SCANCODE_P, "pause"},        {SDL_SCANCODE_R, "restart"},
    // dois jogadores no mesmo teclado
    {SDL_SCANCODE_W, "p1up"},         {SDL_SCANCODE_UP, "p2up"},
    {SDL_SCANCODE_S, "p1down"},       {SDL_SCANCODE_DOWN, "p2down"},
    {SDL_SCANCODE_A, "p1left"},       {SDL_SCANCODE_LEFT, "p2left"},
    {SDL_SCANCODE_D, "p1right"},      {SDL_SCANCODE_RIGHT, "p2right"},
    {SDL_SCANCODE_F, "p1action"},     {SDL_SCANCODE_J, "p2action"},
    {SDL_SCANCODE_G, "p1secondary"},  {SDL_SCANCODE_K, "p2secondary"},
    {SDL_SCANCODE_V, "p1boost"},      {SDL_SCANCODE_N, "p2boost"},
    {SDL_SCANCODE_B, "p1mode"},       {SDL_SCANCODE_M, "p2mode"},
};
struct Button {
  SDL_GamepadButton code;
  const char *name;
};
constexpr Button buttons[] = {
    {SDL_GAMEPAD_BUTTON_SOUTH, "action"},     {SDL_GAMEPAD_BUTTON_EAST, "secondary"},
    {SDL_GAMEPAD_BUTTON_WEST, "boost"},       {SDL_GAMEPAD_BUTTON_NORTH, "mode"},
    {SDL_GAMEPAD_BUTTON_START, "start"},      {SDL_GAMEPAD_BUTTON_BACK, "pause"},
    {SDL_GAMEPAD_BUTTON_DPAD_UP, "up"},       {SDL_GAMEPAD_BUTTON_DPAD_DOWN, "down"},
    {SDL_GAMEPAD_BUTTON_DPAD_LEFT, "left"},   {SDL_GAMEPAD_BUTTON_DPAD_RIGHT, "right"},
    {SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, "prev"}, {SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, "next"},
    {SDL_GAMEPAD_BUTTON_LEFT_STICK, "stickL"}, {SDL_GAMEPAD_BUTTON_RIGHT_STICK, "stickR"},
};
constexpr int triggerCode = 100;
constexpr SDL_GamepadAxis triggers[] = {SDL_GAMEPAD_AXIS_LEFT_TRIGGER,
                                        SDL_GAMEPAD_AXIS_RIGHT_TRIGGER};
std::string family(SDL_Gamepad *pad) {
  if (const char *deck = SDL_getenv("SteamDeck"); deck && *deck == '1')
    return "deck";
  switch (SDL_GetGamepadType(pad)) {
  case SDL_GAMEPAD_TYPE_PS3:
  case SDL_GAMEPAD_TYPE_PS4:
  case SDL_GAMEPAD_TYPE_PS5:
    return "playstation";
  case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO:
  case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
  case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
  case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR:
    return "switch";
  default:
    return "xbox";
  }
}
} // namespace

Input::Input(const J &scene) {
  const auto bindings = scene.value("bindings", J::object());
  for (const auto &[name, key] : bindings.items()) {
    const auto where = "scene.json: bindings." + name;
    check(key.is_string(), where + " precisa ser o nome de uma tecla");
    const auto code = SDL_GetScancodeFromName(key.get_ref<const std::string &>().c_str());
    check(code != SDL_SCANCODE_UNKNOWN, where + ": tecla desconhecida: " + dump(key));
    extra.emplace_back(name, code);
  }
  const auto escape = scene.value("escape", J("quit"));
  check(escape == "quit" || escape == "pause", "scene.json: escape é \"quit\" ou \"pause\"");
  if (escape == "pause")
    extra.emplace_back("pause", SDL_SCANCODE_ESCAPE);
  use(J::object());
}
void Input::use(const J &wanted) {
  if (wanted == chosen)
    return;
  chosen = wanted;
  keymap.clear(), padmap.clear();
  std::set<std::string> noKeys, noPad; // ações com escolha própria perdem o padrão
  if (wanted.is_object())
    for (const auto &[action, list] : wanted.items())
      for (const auto &item : list) {
        if (!item.is_string())
          continue;
        const auto &name = item.get_ref<const std::string &>();
        if (!name.starts_with("pad:")) {
          const auto code = SDL_GetScancodeFromName(name.c_str());
          if (code != SDL_SCANCODE_UNKNOWN)
            keymap.emplace_back(action, code), noKeys.insert(action);
        } else if (name == "pad:lefttrigger" || name == "pad:righttrigger")
          padmap.emplace_back(action, triggerCode + (name == "pad:righttrigger")), noPad.insert(action);
        else if (const auto code = SDL_GetGamepadButtonFromString(name.c_str() + 4);
                 code != SDL_GAMEPAD_BUTTON_INVALID)
          padmap.emplace_back(action, code), noPad.insert(action);
      }
  for (const auto &key : keys)
    if (!noKeys.contains(key.name))
      keymap.emplace_back(key.name, key.code);
  for (const auto &[name, code] : extra)
    if (!noKeys.contains(name))
      keymap.emplace_back(name, code);
  for (const auto &button : buttons)
    if (!noPad.contains(button.name))
      padmap.emplace_back(button.name, button.code);
  for (int side = 0; side < 2; ++side)
    if (const char *name = side ? "zr" : "zl"; !noPad.contains(name))
      padmap.emplace_back(name, triggerCode + side);
}
void Input::rumble(const J &wanted) {
  auto part = [&](const char *key, double other) {
    const auto v = wanted.value(key, J(other));
    return v.is_number() ? std::clamp(v.get<double>(), 0., 10.) : other;
  };
  if (pads[lastPad] && !device.empty())
    SDL_RumbleGamepad(pads[lastPad], Uint16(std::min(1., part("low", .5)) * 65535),
                      Uint16(std::min(1., part("high", .5)) * 65535),
                      Uint32(part("seconds", .2) * 1000));
}
Input::~Input() {
  for (auto *pad : pads)
    SDL_CloseGamepad(pad);
}
void Input::event(const SDL_Event &e) {
  auto press = [&](size_t n, int code, const char *raw) {
    device = family(pads[n]), lastPad = n;
    pressed = std::string("pad:") + (raw ? raw : "");
    for (const auto &[name, wanted] : padmap)
      if (wanted == code) {
        latched.insert((n ? "p2" : "p1") + name);
        latched.insert(name); // sem prefixo, vale qualquer controle
      }
  };
  switch (e.type) {
  case SDL_EVENT_KEY_DOWN:
    if (e.key.repeat)
      break;
    device.clear();
    pressed = SDL_GetScancodeName(e.key.scancode);
    for (const auto &[name, code] : keymap)
      if (code == e.key.scancode)
        latched.insert(name);
    break;
  case SDL_EVENT_MOUSE_BUTTON_DOWN:
    device.clear();
    if (e.button.button == SDL_BUTTON_LEFT)
      latched.insert("click");
    if (e.button.button == SDL_BUTTON_RIGHT)
      latched.insert("rightClick");
    break;
  case SDL_EVENT_MOUSE_WHEEL:
    wheel += e.wheel.y;
    break;
  case SDL_EVENT_WINDOW_FOCUS_LOST:
    away = true;
    break;
  case SDL_EVENT_WINDOW_FOCUS_GAINED:
    away = false;
    break;
  case SDL_EVENT_GAMEPAD_ADDED:
    for (auto *pad : pads)
      if (pad && SDL_GetGamepadID(pad) == e.gdevice.which)
        return;
    for (auto &pad : pads)
      if (!pad) {
        pad = SDL_OpenGamepad(e.gdevice.which);
        break;
      }
    break;
  case SDL_EVENT_GAMEPAD_REMOVED:
    for (auto &pad : pads)
      if (pad && SDL_GetGamepadID(pad) == e.gdevice.which) {
        SDL_CloseGamepad(pad);
        pad = nullptr;
        latched.insert("away"); // ficou sem pilha no meio do jogo
      }
    break;
  case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    for (size_t n = 0; n < pads.size(); ++n)
      if (pads[n] && SDL_GetGamepadID(pads[n]) == e.gbutton.which)
        press(n, e.gbutton.button, SDL_GetGamepadStringForButton(SDL_GamepadButton(e.gbutton.button)));
    break;
  case SDL_EVENT_GAMEPAD_AXIS_MOTION:
    for (size_t n = 0; n < pads.size(); ++n)
      for (int side = 0; side < 2; ++side)
        if (pads[n] && SDL_GetGamepadID(pads[n]) == e.gaxis.which && triggers[side] == e.gaxis.axis) {
          const bool now = e.gaxis.value > 12000;
          if (now && !pulled[n][size_t(side)])
            press(n, triggerCode + side, side ? "righttrigger" : "lefttrigger");
          pulled[n][size_t(side)] = now;
        }
    break;
  default:
    break;
  }
}
J Input::take(SDL_FPoint pointer) {
  J out = J::object();
  const bool *down = SDL_GetKeyboardState(nullptr);
  for (const auto &[name, code] : keymap)
    if (down[code])
      out[name] = true;
  const auto mouse = SDL_GetMouseState(nullptr, nullptr);
  if (mouse & SDL_BUTTON_LMASK)
    out["click"] = true;
  if (mouse & SDL_BUTTON_RMASK)
    out["rightClick"] = true;
  out["pointerX"] = pointer.x;
  out["pointerY"] = pointer.y;
  if (away)
    out["away"] = true;
  if (wheel != 0)
    out["wheel"] = wheel;
  for (size_t n = 0; n < pads.size(); ++n) {
    auto *pad = pads[n];
    if (!pad)
      continue;
    const std::string player = n ? "p2" : "p1";
    auto press = [&](const std::string &name) {
      out[player + name] = true;
      out[name] = true;
    };
    for (const auto &[name, code] : padmap)
      if (code >= triggerCode ? SDL_GetGamepadAxis(pad, triggers[code - triggerCode]) > 12000
                              : SDL_GetGamepadButton(pad, SDL_GamepadButton(code)))
        press(name);
    auto axis = [&](SDL_GamepadAxis a) {
      const double v = SDL_GetGamepadAxis(pad, a) / 32768.;
      return std::abs(v) < .18 ? 0. : v;
    };
    const double x = axis(SDL_GAMEPAD_AXIS_LEFTX), y = axis(SDL_GAMEPAD_AXIS_LEFTY);
    out[player + "axisX"] = x;
    out[player + "axisY"] = y;
    const std::pair<const char *, SDL_GamepadAxis> more[] = {
        {"aimX", SDL_GAMEPAD_AXIS_RIGHTX}, {"aimY", SDL_GAMEPAD_AXIS_RIGHTY},
        {"triggerL", triggers[0]}, {"triggerR", triggers[1]}};
    for (const auto &[name, code] : more)
      if (const double v = axis(code); v != 0) {
        out[player + name] = v;
        out[name] = v;
      }
    if (x != 0 || y != 0 || !out.contains("axisX"))
      out["axisX"] = x, out["axisY"] = y;
    if (x < -.5)
      press("left");
    if (x > .5)
      press("right");
    if (y < -.5)
      press("up");
    if (y > .5)
      press("down");
  }
  for (const auto &name : latched)
    out[name] = true;
  if (!device.empty())
    out["device"] = device;
  if (!pressed.empty())
    out["pressed"] = pressed;
  pressed.clear();
  latched.clear();
  wheel = 0;
  return out;
}
} // namespace adam
