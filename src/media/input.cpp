#include "input.hpp"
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
};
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
}
Input::~Input() {
  for (auto *pad : pads)
    SDL_CloseGamepad(pad);
}
void Input::event(const SDL_Event &e) {
  switch (e.type) {
  case SDL_EVENT_KEY_DOWN:
    if (e.key.repeat)
      break;
    for (const auto &key : keys)
      if (key.code == e.key.scancode)
        latched.insert(key.name);
    for (const auto &[name, code] : extra)
      if (code == e.key.scancode)
        latched.insert(name);
    break;
  case SDL_EVENT_MOUSE_BUTTON_DOWN:
    if (e.button.button == SDL_BUTTON_LEFT)
      latched.insert("click");
    if (e.button.button == SDL_BUTTON_RIGHT)
      latched.insert("rightClick");
    break;
  case SDL_EVENT_MOUSE_WHEEL:
    wheel += e.wheel.y;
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
      }
    break;
  case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    for (size_t n = 0; n < pads.size(); ++n)
      if (pads[n] && SDL_GetGamepadID(pads[n]) == e.gbutton.which)
        for (const auto &button : buttons)
          if (button.code == e.gbutton.button) {
            latched.insert((n ? "p2" : "p1") + std::string(button.name));
            if (!n)
              latched.insert(button.name);
          }
    break;
  default:
    break;
  }
}
J Input::take(SDL_FPoint pointer) {
  J out = J::object();
  const bool *down = SDL_GetKeyboardState(nullptr);
  for (const auto &key : keys)
    if (down[key.code])
      out[key.name] = true;
  for (const auto &[name, code] : extra)
    if (down[code])
      out[name] = true;
  const auto mouse = SDL_GetMouseState(nullptr, nullptr);
  if (mouse & SDL_BUTTON_LMASK)
    out["click"] = true;
  if (mouse & SDL_BUTTON_RMASK)
    out["rightClick"] = true;
  out["pointerX"] = pointer.x;
  out["pointerY"] = pointer.y;
  if (wheel != 0)
    out["wheel"] = wheel;
  for (size_t n = 0; n < pads.size(); ++n) {
    auto *pad = pads[n];
    if (!pad)
      continue;
    const std::string player = n ? "p2" : "p1";
    auto press = [&](const char *name) {
      out[player + name] = true;
      if (!n)
        out[name] = true;
    };
    for (const auto &button : buttons)
      if (SDL_GetGamepadButton(pad, button.code))
        press(button.name);
    auto axis = [&](SDL_GamepadAxis a) {
      const double v = SDL_GetGamepadAxis(pad, a) / 32768.;
      return std::abs(v) < .18 ? 0. : v;
    };
    const double x = axis(SDL_GAMEPAD_AXIS_LEFTX), y = axis(SDL_GAMEPAD_AXIS_LEFTY);
    out[player + "axisX"] = x;
    out[player + "axisY"] = y;
    if (!n)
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
  latched.clear();
  wheel = 0;
  return out;
}
} // namespace adam
