#pragma once

namespace adam {

// Mesmo resultado em qualquer sistema, ao contrário de std::sin e parentes. O que afeta o estado
// de uma partida só pode usar estas.
[[nodiscard]] double sin(double x);
[[nodiscard]] double cos(double x);
[[nodiscard]] double atan2(double y, double x);

}  // namespace adam
