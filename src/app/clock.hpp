#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace adam {
// Quantos passos de 1/60 s a janela deve dar em cada quadro desenhado.
class Clock {
  static constexpr double step = 1. / 60;
  std::uint64_t last;
  double debt = 0;
  bool even = true; // o monitor acompanha os passos: nada a interpolar

public:
  explicit Clock(std::uint64_t now) : last(now) {}
  int advance(std::uint64_t now) {
    double passed = double(now - last) * 1e-9;
    last = now;
    // Tela de 60 Hz: a medida oscila em torno de 1/60. Sem este ajuste, de tempos em
    // tempos um quadro teria dois passos e outro nenhum.
    even = std::abs(passed - step) < .0015;
    if (even)
      passed = step;
    // Depois de uma pausa longa o jogo continua de onde estava, sem correr atrás.
    debt += std::min(passed, .1);
    const int steps = int(debt / step + 1e-6);
    debt = std::max(0., debt - steps * step);
    return steps;
  }
  // Quanto do caminho entre o passo anterior (0) e o atual (1) mostrar neste quadro.
  double fraction() const { return even ? 1 : debt / step; }
};
} // namespace adam
