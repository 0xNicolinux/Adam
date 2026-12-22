#include "input.hpp"
#include <cmath>

namespace adam {
namespace {
const char *named(SDL_Scancode code) {
  switch (code) {
  case SDL_SCANCODE_W:
  case SDL_SCANCODE_UP:
    return "up";
  case SDL_SCANCODE_S:
  case SDL_SCANCODE_DOWN:
    return "down";
  case SDL_SCANCODE_A:
  case SDL_SCANCODE_LEFT:
    return "left";
  case SDL_SCANCODE_D:
  case SDL_SCANCODE_RIGHT:
    return "right";
  case SDL_SCANCODE_SPACE:
    return "action";
  case SDL_SCANCODE_E:
    return "secondary";
  case SDL_SCANCODE_RETURN:
    return "start";
  case SDL_SCANCODE_P:
    return "pause";
  case SDL_SCANCODE_R:
    return "restart";
  case SDL_SCANCODE_M:
    return "mode";
  case SDL_SCANCODE_LSHIFT:
  case SDL_SCANCODE_RSHIFT:
    return "boost";
  default:
    return nullptr;
  }
}
const char *named(int button) {
  switch (button) {
  case SDL_GAMEPAD_BUTTON_SOUTH:
    return "action";
  case SDL_GAMEPAD_BUTTON_EAST:
    return "secondary";
  case SDL_GAMEPAD_BUTTON_WEST:
    return "boost";
  case SDL_GAMEPAD_BUTTON_NORTH:
    return "mode";
  case SDL_GAMEPAD_BUTTON_START:
    return "start";
  case SDL_GAMEPAD_BUTTON_BACK:
    return "pause";
  case SDL_GAMEPAD_BUTTON_DPAD_UP:
    return "up";
  case SDL_GAMEPAD_BUTTON_DPAD_DOWN:
    return "down";
  case SDL_GAMEPAD_BUTTON_DPAD_LEFT:
    return "left";
  case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:
    return "right";
  default:
    return nullptr;
  }
}
} // namespace

Input::Input() { SDL_InitSubSystem(SDL_INIT_GAMEPAD); }
Input::~Input() { SDL_CloseGamepad(pad); }

void Input::event(const SDL_Event &ev) {
  if (ev.type == SDL_EVENT_GAMEPAD_ADDED && !pad)
    pad = SDL_OpenGamepad(ev.gdevice.which);
  if (ev.type == SDL_EVENT_GAMEPAD_REMOVED && pad &&
      SDL_GetGamepadID(pad) == ev.gdevice.which) {
    SDL_CloseGamepad(pad);
    pad = nullptr;
  }
  if (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat)
    if (auto name = named(ev.key.scancode))
      latched.insert(name);
  if (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN)
    if (auto name = named(int(ev.gbutton.button)))
      latched.insert(name);
  if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN)
    latched.insert(ev.button.button == SDL_BUTTON_RIGHT ? "rightClick"
                                                        : "click");
}

// pointerX e pointerY chegam já em coordenadas de jogo (960 x 540).
J Input::sample(float pointerX, float pointerY) {
  J i(Json::objectValue);
  auto keys = SDL_GetKeyboardState(nullptr);
  for (int code = 0; code < SDL_SCANCODE_COUNT; ++code)
    if (keys[code])
      if (auto name = named(SDL_Scancode(code)))
        i[name] = true;
  auto mouse = SDL_GetMouseState(nullptr, nullptr);
  i["pointerX"] = pointerX;
  i["pointerY"] = pointerY;
  if (mouse & SDL_BUTTON_LMASK) {
    i["click"] = true;
    i["mouse"] = pointerY;
  }
  if (mouse & SDL_BUTTON_RMASK)
    i["rightClick"] = true;
  if (pad) {
    for (int b = 0; b < SDL_GAMEPAD_BUTTON_COUNT; ++b)
      if (SDL_GetGamepadButton(pad, SDL_GamepadButton(b)))
        if (auto name = named(b))
          i[name] = true;
    auto axis = [&](SDL_GamepadAxis a) {
      double v = SDL_GetGamepadAxis(pad, a) / 32768.;
      return std::abs(v) < 0.18 ? 0.0 : v;
    };
    double x = axis(SDL_GAMEPAD_AXIS_LEFTX), y = axis(SDL_GAMEPAD_AXIS_LEFTY);
    i["steer"] = x;
    i["axis"] = y;
    if (x < -0.5)
      i["left"] = true;
    if (x > 0.5)
      i["right"] = true;
    if (y < -0.5)
      i["up"] = true;
    if (y > 0.5)
      i["down"] = true;
  }
  return i;
}

// Aplica os toques retidos a um passo e os descarta.
J Input::consume(J input) {
  for (auto &name : latched)
    input[name] = true;
  latched.clear();
  if (input["restart"].asBool())
    input["reset"] = true;
  return input;
}
} // namespace adam
