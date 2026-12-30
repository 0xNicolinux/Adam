#pragma once
#include <cstddef>
#include <span>
#include <vector>

namespace adam {

// Um WAV de 16 bits, dois lados, a partir de amostras de -1 a 1.
[[nodiscard]] std::vector<std::byte> writeSound(std::span<const float> samples);

}  // namespace adam
