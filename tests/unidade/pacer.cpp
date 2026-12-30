#include "app/pacer.hpp"

#include <doctest.h>

#include <algorithm>
#include <utility>

#include "render/quality.hpp"

namespace {

// Uma placa em que o quadro custa fixed e mais area na escala inteira, e que responde com dois quadros de
// atraso.
struct Card {
  double fixed = 0, area = 0;
};

struct Match {
  adam::Pacer pacer;
  float now = 1, last = 1, before = 1;  // a escala deste quadro e a dos dois anteriores
  double processor = 1000.0 / 60;       // quanto o resto do jogo leva por quadro
  // Devolve quantas vezes a escala mudou.
  int play(const Card& card, int frames) {
    int changes = 0;
    for (int i = 0; i < frames; ++i) {
      const double cost = card.fixed + (card.area * static_cast<double>(before * before));
      const float next = pacer.next(cost, std::max(cost, processor));
      changes += next != now ? 1 : 0;
      before = std::exchange(last, std::exchange(now, next));
    }
    return changes;
  }
};

}  // namespace

TEST_CASE("placa que dá conta fica com a imagem inteira") {
  Match match;
  CHECK(match.play({.fixed = 3, .area = 9}, 2000) == 0);
}

TEST_CASE("placa fraca desce em meio segundo e fica parada onde cabe") {
  Match match;
  const Card slow{.fixed = 4, .area = 22};
  match.play(slow, 60);
  CHECK(slow.fixed + (slow.area * static_cast<double>(match.now * match.now)) < 15);
  CHECK(match.now > 0.5F);
  CHECK(match.play(slow, 5000) == 0);
}

TEST_CASE("quando a cena pesada acaba, a imagem volta a ser inteira") {
  Match match;
  match.play({.fixed = 8, .area = 40}, 300);
  CHECK(match.now == 0.5F);
  match.play({.fixed = 2, .area = 6}, 2000);
  CHECK(match.now == 1);
}

TEST_CASE("um quadro que engasga não muda nada, e sem medida também não") {
  Match match;
  CHECK(match.pacer.next(0, 16) == 1);
  match.play({.fixed = 2, .area = 8}, 100);
  CHECK(match.pacer.next(45, 45) == 1);
  CHECK(match.play({.fixed = 2, .area = 8}, 300) == 0);
}

TEST_CASE("quando quem atrasa é o processador, a imagem fica inteira") {
  Match match;
  match.processor = 60;
  CHECK(match.play({.fixed = 4, .area = 22}, 500) == 0);
}

TEST_CASE("quem pede mais quadros por segundo tem uma imagem mais leve") {
  adam::Pacer calm;
  adam::Pacer quick;
  float full = 1, light = 1;
  for (int i = 0; i < 300; ++i) {
    full = calm.next(10, 10);
    light = quick.next(10, 10, 1000.0 / 120);
  }
  CHECK(full == 1);
  CHECK(light < 1);
  CHECK(calm.level() == adam::Preset::high);
}
