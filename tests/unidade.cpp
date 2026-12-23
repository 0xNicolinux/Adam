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
    adam::Clock fast(at);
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
  expect(clock.fraction() < 1, "sem vsync de 60 Hz há fração");
  clock.advance(now += 16'600'000);
  expect(clock.fraction() == 1, "a 60 Hz mostra o passo atual, sem atraso");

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
