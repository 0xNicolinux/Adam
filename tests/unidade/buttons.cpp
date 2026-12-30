#include "plataforma/buttons.hpp"

#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_joystick.h>
#include <SDL3/SDL_stdinc.h>
#include <doctest.h>

#include <optional>
#include <string>

#include "must.hpp"
#include "plataforma/window.hpp"

using adam::Buttons;

// Um controle de mentira, que o SDL trata como um de verdade, em uma janela que não aparece.
TEST_CASE("um controle ligado com o jogo aberto") {
  SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
  SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
  const adam::Window window = must(adam::Window::open("teste", {.width = 64, .height = 64}));
  CHECK(Buttons::known("Space"));
  CHECK(Buttons::known("pad:lefttrigger"));
  CHECK(Buttons::known("pad:leftx-"));
  CHECK(Buttons::known("mouse:left"));
  CHECK(!Buttons::known("pad:nada"));
  CHECK(!Buttons::known("Nada"));

  SDL_VirtualJoystickDesc about;
  SDL_INIT_INTERFACE(&about);
  about.type = SDL_JOYSTICK_TYPE_GAMEPAD;
  about.naxes = SDL_GAMEPAD_AXIS_COUNT;
  about.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
  const SDL_JoystickID id = SDL_AttachVirtualJoystick(&about);
  REQUIRE(id != 0);
  REQUIRE(adam::Window::poll(true));
  SDL_Joystick* const pad = SDL_OpenJoystick(id);
  REQUIRE(pad != nullptr);

  SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_SOUTH, true);
  (void)adam::Window::poll(true);
  CHECK(Buttons::value("pad:a") == 1);
  CHECK(Buttons::pressed() == std::optional<std::string>("pad:a"));
  CHECK(Buttons::padInHand());
  // Solto antes do passo seguinte, o toque ainda conta uma vez.
  SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_SOUTH, false);
  (void)adam::Window::poll(true);
  CHECK(Buttons::value("pad:a") == 1);
  Buttons::forgetTaps();
  CHECK(Buttons::value("pad:a") == 0);

  // Mudo até ser solto.
  SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_SOUTH, true);
  (void)adam::Window::poll(true);
  Buttons::mute("pad:a");
  Buttons::forgetTaps();
  (void)adam::Window::poll(true);
  CHECK(Buttons::value("pad:a") == 0);
  SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_SOUTH, false);
  (void)adam::Window::poll(true);
  SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_SOUTH, true);
  (void)adam::Window::poll(true);
  CHECK(Buttons::value("pad:a") == 1);

  SDL_SetJoystickVirtualAxis(pad, SDL_GAMEPAD_AXIS_LEFTX, -32768);
  (void)adam::Window::poll(true);
  CHECK(Buttons::value("pad:leftx") == doctest::Approx(-1));
  CHECK(Buttons::value("pad:leftx-") == doctest::Approx(1));
  CHECK(Buttons::value("pad:leftx+") == 0);
  SDL_SetJoystickVirtualAxis(pad, SDL_GAMEPAD_AXIS_LEFTX, 3000);  // a folga da alavanca
  (void)adam::Window::poll(true);
  CHECK(Buttons::value("pad:leftx") == 0);

  Buttons::forgetTaps();
  SDL_CloseJoystick(pad);
  SDL_DetachVirtualJoystick(id);
  (void)adam::Window::poll(true);
  CHECK(Buttons::value("pad:a") == 0);
}
