#include "som/echo.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

#include "som/sound_reader.hpp"

namespace adam {

Echo::Echo() {
  // Tamanhos primos entre si, de 23 a 67 ms: as voltas não caem juntas e não soam como metal.
  constexpr std::array<std::size_t, count> sizes = {1123, 1409, 1693, 1973, 2281, 2593, 2909, 3217};
  for (std::size_t i = 0; i < count; ++i) lines_.at(i).memory.assign(sizes.at(i), 0);
  length(1.2F);
}

void Echo::length(float seconds) {
  if (seconds == seconds_) return;
  seconds_ = seconds;
  const float whole = std::max(seconds, 0.05F) * static_cast<float>(soundRate);
  for (Line& line : lines_) line.keep = std::pow(0.001F, static_cast<float>(line.memory.size()) / whole);
}

void Echo::run(float left, float right, float& outLeft, float& outRight) {
  std::array<float, count> back{};
  float sum = 0;
  for (std::size_t i = 0; i < count; ++i) {
    Line& line = lines_.at(i);
    line.dull += (line.memory[line.at] - line.dull) * 0.55F;
    back.at(i) = line.dull * line.keep;
    sum += back.at(i);
  }
  // Cada atraso recebe a si mesmo menos um quarto da soma: mistura todos sem criar nem perder força.
  for (std::size_t i = 0; i < count; ++i) {
    Line& line = lines_.at(i);
    line.memory[line.at] = back.at(i) - (sum * 0.25F) + ((i % 2 == 0 ? left : right) * 0.5F);
    line.at = (line.at + 1) % line.memory.size();
    (i % 2 == 0 ? outLeft : outRight) += (i % 4 < 2 ? back.at(i) : -back.at(i)) * 0.5F;
  }
}

}  // namespace adam
