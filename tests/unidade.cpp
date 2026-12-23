// Peças que não dá para exercitar de fora sem abrir uma janela.
#include "app/clock.hpp"
#include "media/input.hpp"
#include <iostream>

static int failures = 0;
static void expect(bool ok, const char *what) {
  if (!ok) {
    std::cerr << "falhou: " << what << '\n';
    ++failures;
  }
}
static int run(adam::Clock &clock, std::uint64_t &now, std::uint64_t gap, int frames) {
  int steps = 0;
  for (int n = 0; n < frames; ++n)
    steps += clock.advance(now += gap);
  return steps;
}

int main() {
  std::uint64_t now = 1000;
  adam::Clock clock(now);
  bool even = true;
  for (int n = 0; n < 600; ++n) // 60 Hz com a oscilação normal do vsync
    even = even && clock.advance(now += n % 2 ? 16'100'000 : 17'200'000) == 1;
  expect(even, "a 60 Hz, um passo por quadro");
  expect(std::abs(run(clock, now, 6'944'444, 144) - 60) <= 1, "a 144 Hz, 60 passos por segundo");
  expect(std::abs(run(clock, now, 33'333'333, 30) - 60) <= 1, "a 30 Hz, 60 passos por segundo");
  expect(clock.advance(now += 5'000'000'000) <= 7, "depois de uma pausa o jogo não corre atrás");

  // Uma bola a 3 px por passo, vista a 144 Hz: anda sempre o mesmo tanto e nunca volta.
  {
    std::uint64_t at = 1000;
    adam::Clock fast(at, 6'944'444e-9);
    adam::J old, state{{"n", 0}, {"entities", {{{"id", "a"}, {"x", 0}}, {{"id", "b"}, {"x", 0}}}}};
    old = state;
    double shown = 0, low = 9, high = -9;
    for (int frame = 0; frame < 288; ++frame) {
      for (int n = fast.advance(at += 6'944'444); n > 0; --n) {
        old = state;
        state["n"] = state["n"].get<int>() + 1;
        state["entities"][0]["x"] = state["entities"][0]["x"].get<int>() + 3;
        state["entities"][1]["x"] = state["n"].get<int>() % 2 * 500;
      }
      const auto seen = adam::between(old, state, fast.fraction(), {"entities.*.x"}, 120);
      const double x = seen["entities"][0]["x"];
      if (frame > 10)
        low = std::min(low, x - shown), high = std::max(high, x - shown);
      shown = x;
      expect(seen["n"] == state["n"], "só os campos pedidos mudam");
      expect(seen["entities"][1]["x"] == state["entities"][1]["x"], "teletransporte não passa pelo meio");
    }
    expect(low > 1.2 && high < 1.3, "a 144 Hz o movimento é uniforme");
    adam::J swapped{{"entities", {{{"id", "b"}, {"x", 10}}, {{"id", "a"}, {"x", 20}}}}};
    adam::J first{{"entities", {{{"id", "a"}, {"x", 10}}, {{"id", "b"}, {"x", 20}}}}};
    const auto half = adam::between(first, swapped, .5, {"entities.*.x"}, 120);
    expect(half["entities"][0]["x"] == 15. && half["entities"][1]["x"] == 15., "casa pelo id");
  }
  clock.screen(1. / 144);
  clock.advance(now += 6'944'444);
  expect(clock.fraction() < 1, "fora dos 60 Hz há fração");
  clock.screen(1. / 60);
  clock.advance(now += 16'600'000);
  expect(clock.fraction() == 1, "a 60 Hz mostra o passo atual, sem atraso");

  // A 180 Hz com medidas tremidas, o tempo do jogo anda no compasso da tela.
  {
    std::uint64_t at = 1000;
    adam::Clock tv(at, 1. / 180);
    double shown = 0, low = 9, high = -9, steps = 0;
    for (int n = 0; n < 1800; ++n) {
      steps += tv.advance(at += n % 3 ? 5'055'555 : 6'555'555);
      const double x = steps + tv.fraction();
      if (n > 10)
        low = std::min(low, x - shown), high = std::max(high, x - shown);
      shown = x;
    }
    expect(low > .33 && high < .34, "a 180 Hz o tremor da medida não chega à tela");
    expect(std::abs(steps - 600) <= 1, "a 180 Hz, 60 passos por segundo");
  }
  { // sem vsync o laço espera; com ele, não
    std::uint64_t at = 0, idle = 0;
    adam::Pace pace(5'555'555);
    for (int n = 0; n < 200; ++n)
      at += 1'000'000 + pace.wait(at + 1'000'000);
    expect(at > 170 * 5'555'555ull, "sem vsync o laço não gira solto");
    at = 0;
    adam::Pace slow(5'555'555);
    slow.limit(16'666'666);
    for (int n = 0; n < 120; ++n)
      at += 1'000'000 + slow.wait(at + 1'000'000);
    expect(at > 1'950'000'000ull && at < 2'050'000'000ull, "o limite de 60 por segundo vale desde o primeiro quadro");
    slow.limit(0);
    expect(slow.wait(at) == 0, "sem limite não há espera");
    adam::Clock loose(1000, 0);
    std::uint64_t when = 1000;
    expect(std::abs(run(loose, when, 1'234'567, 810) - 60) <= 1, "sem vsync nem limite, 60 passos por segundo");
    adam::Pace held(5'555'555);
    for (int n = 0; n < 200; ++n)
      idle += held.wait(at += n % 2 ? 5'500'000 : 5'611'110);
    expect(idle == 0, "com vsync não há espera extra");
  }

  adam::Input input(adam::J{{"bindings", {{"mapa", "Tab"}}}});
  SDL_Event e{};
  e.type = SDL_EVENT_KEY_DOWN;
  for (auto code : {SDL_SCANCODE_A, SDL_SCANCODE_RIGHT, SDL_SCANCODE_J, SDL_SCANCODE_TAB}) {
    e.key.scancode = code;
    input.event(e);
  }
  e = {};
  e.type = SDL_EVENT_MOUSE_WHEEL;
  e.wheel.y = 2;
  input.event(e);
  const auto first = input.take({3, 4}), second = input.take({3, 4});
  expect(first.contains("left") && first.contains("p1left") && !first.contains("p1right") &&
             first.contains("p2right") && first.contains("p2action") && first.contains("mapa"),
         "teclas viram ações dos dois jogadores e das bindings");
  expect(first["pointerX"] == 3 && first["wheel"] == 2, "ponteiro e roda");
  expect(!second.contains("left") && !second.contains("wheel"), "um toque vale por um quadro");

  // Troca de tecla: só aquela ação perde o padrão.
  input.use(adam::J{{"action", {"K", "pad:x"}}});
  e = {};
  e.type = SDL_EVENT_KEY_DOWN;
  for (auto code : {SDL_SCANCODE_SPACE, SDL_SCANCODE_A}) {
    e.key.scancode = code;
    input.event(e);
  }
  auto now2 = input.take({});
  expect(!now2.contains("action") && now2.contains("left") && now2["pressed"] == "A", "Espaço deixou de agir");
  e.key.scancode = SDL_SCANCODE_K;
  input.event(e);
  expect(input.take({}).contains("action"), "K passou a agir");
  e = {};
  e.type = SDL_EVENT_WINDOW_FOCUS_LOST;
  input.event(e);
  const bool gone = input.take({}).contains("away") && input.take({}).contains("away");
  e.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
  input.event(e);
  expect(gone && !input.take({}).contains("away"), "away vale enquanto a janela está sem foco");

  // Controle virtual da SDL: botões trocados, gatilho, segundo analógico e tipo.
  SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
  SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
  expect(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD), "SDL sem janela");
  SDL_VirtualJoystickDesc desc;
  SDL_INIT_INTERFACE(&desc);
  desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
  desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
  desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
  desc.axis_mask = (1u << SDL_GAMEPAD_AXIS_COUNT) - 1;
  desc.button_mask = (1u << SDL_GAMEPAD_BUTTON_COUNT) - 1;
  const auto id = SDL_AttachVirtualJoystick(&desc);
  expect(id != 0, "controle virtual");
  if (auto *joystick = SDL_OpenJoystick(id)) {
    auto pump = [&] {
      SDL_UpdateJoysticks();
      for (SDL_Event each; SDL_PollEvent(&each);)
        if (each.type >= SDL_EVENT_JOYSTICK_AXIS_MOTION && each.type < SDL_EVENT_FINGER_DOWN)
          input.event(each);
      return input.take({});
    };
    pump();
    SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_WEST, true);
    SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_RIGHTX, 32767);
    SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 32767);
    const auto held = pump();
    expect(held.contains("action") && (held.contains("p1action") || held.contains("p2action")), "o botão trocado age");
    expect(held.contains("zr") && held.value("triggerR", 0.) > .9 && held.value("aimX", 0.) > .9,
           "gatilho e segundo analógico");
    expect(held.value("device", "") == "xbox" && held.contains("pressed"), "tipo do controle e botão cru");
    SDL_CloseJoystick(joystick);
  }
  return failures;
}
