#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace adam {
// Quantos passos de 1/60 s a janela deve dar em cada quadro desenhado.
class Clock {
  static constexpr double step = 1. / 60;
  std::uint64_t last;
  double period, debt = 0, drift = 0;

  // O monitor acompanha os passos: nada a interpolar.
  bool even() const { return std::abs(period - step) < .0004; }

public:
  // period: quanto dura um quadro da tela, em segundos; 0 quando nada marca o compasso.
  explicit Clock(std::uint64_t now, double period = step) : last(now), period(period) {}
  void screen(double seconds) {
    if (std::abs(seconds - period) > 1e-6)
      period = seconds, drift = 0;
  }
  int advance(std::uint64_t now) {
    double passed = double(now - last) * 1e-9;
    last = now;
    // A imagem aparece no compasso da tela, mas a medida oscila em torno dele. Contar em quadros
    // inteiros da tela tira o tremor do movimento; a sobra se acumula e volta quando soma um quadro.
    const double whole = period > 0 ? std::max(1., std::round(passed / period)) * period : 0;
    if (period > 0 && std::abs(passed - whole) < period * .35 && std::abs(drift + passed - whole) < period) {
      drift += passed - whole;
      passed = whole;
    } else
      passed = std::max(0., passed + drift), drift = 0;
    // Depois de uma pausa longa o jogo continua de onde estava, sem correr atrás.
    debt += std::min(passed, .1);
    const int steps = int(debt / step + (even() ? .05 : 1e-6));
    debt = std::max(0., debt - steps * step);
    return steps;
  }
  // Quanto do caminho entre o passo anterior (0) e o atual (1) mostrar neste quadro.
  double fraction() const { return even() ? 1 : debt / step; }
};

// Segura o laço no compasso da tela quando o vsync não segura (janela escondida, alguns
// compositores em tela cheia). Com o vsync valendo, não faz nada.
class Pace {
  std::uint64_t period, start = 0, due = 0;
  int frames = 0;
  bool loose = false, fixed = false;

public:
  explicit Pace(std::uint64_t period) : period(period) {}
  // A janela mudou: o vsync pode ter voltado.
  void reset(std::uint64_t next) { period = next, frames = 0, loose = fixed; }
  // Segura sempre em `next` nanossegundos por quadro, com ou sem vsync; 0 deixa correr solto.
  void limit(std::uint64_t next) { fixed = true, reset(next); }
  // Volta a só cobrir a falta do vsync.
  void follow(std::uint64_t next) { fixed = false, reset(next); }
  // Quantos nanossegundos esperar depois de apresentar.
  std::uint64_t wait(std::uint64_t now) {
    if (!period)
      return 0;
    if (!loose) {
      if (frames == 0)
        start = now;
      if (frames++ < 24)
        return 0;
      loose = now - start < 24 * period * 9 / 10;
      frames = 0, due = now;
      if (!loose)
        return 0;
    }
    due += period;
    if (due + period < now) // ficou para trás: recomeça daqui
      due = now;
    return due > now ? due - now : 0;
  }
};
} // namespace adam
