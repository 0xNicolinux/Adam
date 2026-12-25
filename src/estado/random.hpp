#pragma once
#include <bit>
#include <cstdint>

namespace adam {

// Sorteio do jogo (SplitMix64). O estado é um número só e entra no save.
struct Random {
  std::uint64_t state = 0;

  std::uint64_t next() {
    state += 0x9e3779b97f4a7c15U;
    std::uint64_t z = state;
    z = (z ^ (z >> 30U)) * 0xbf58476d1ce4e5b9U;
    z = (z ^ (z >> 27U)) * 0x94d049bb133111ebU;
    return z ^ (z >> 31U);
  }
  // De 0 até antes de 1.
  double unit() { return static_cast<double>(next() >> 11U) * 0x1.0p-53; }
};

}  // namespace adam
