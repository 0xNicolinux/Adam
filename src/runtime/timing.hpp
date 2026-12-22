#pragma once
#include <algorithm>
#include <cstdint>

// Passo fixo de 1/60 s. Os tempos vêm de fora, em nanossegundos.
namespace adam {
// Um passo por quadro: diz quanto dormir até o próximo.
class FramePacer {
  uint64_t deadline;

public:
  explicit FramePacer(uint64_t now) : deadline(now) {}
  uint64_t delay(uint64_t now) {
    deadline += 16666667;
    if (deadline > now)
      return deadline - now;
    deadline = now; // atrasado: não tenta recuperar
    return 0;
  }
};

// Quadros livres: acumula o tempo e libera os passos devidos.
class FixedStep {
  uint64_t last;
  double elapsed = 0;

public:
  explicit FixedStep(uint64_t now) : last(now) {}
  void advance(uint64_t now) {
    // O limite evita a espiral de passos depois de uma pausa longa.
    elapsed += std::min(0.25, (now - last) * 1e-9);
    last = now;
  }
  bool consume() {
    if (elapsed < 1.0 / 60)
      return false;
    elapsed -= 1.0 / 60;
    return true;
  }
};
} // namespace adam
