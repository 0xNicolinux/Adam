#pragma once
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

#include "base/error.hpp"

namespace adam {

constexpr std::uint32_t soundRate = 48000;

// Um som inteiro na memória, em dois lados, a 48 mil amostras por segundo.
struct Recording {
  std::vector<std::int16_t> samples;  // esquerda, direita, esquerda...
  [[nodiscard]] std::size_t frames() const { return samples.size() / 2; }
};

// Lê WAV, FLAC ou MP3.
Result<Recording> readSound(std::string_view bytes);

}  // namespace adam
