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
  return failures;
}
