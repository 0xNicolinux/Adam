#include "som/sound_writer.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

#include "som/sound_reader.hpp"

namespace adam {

std::vector<std::byte> writeSound(std::span<const float> samples) {
  std::vector<std::byte> out;
  const auto number = [&out](std::uint32_t value, std::uint32_t bytes) {
    for (std::uint32_t i = 0; i < bytes; ++i)
      out.push_back(static_cast<std::byte>((value >> (8U * i)) & 0xFFU));
  };
  const auto text = [&out](std::string_view mark) {
    for (const char c : mark) out.push_back(static_cast<std::byte>(c));
  };
  const auto size = static_cast<std::uint32_t>(samples.size() * 2);
  text("RIFF");
  number(36 + size, 4);
  text("WAVEfmt ");
  number(16, 4);
  number(1, 2);  // sem compressão
  number(2, 2);
  number(soundRate, 4);
  number(soundRate * 4, 4);
  number(4, 2);
  number(16, 2);
  text("data");
  number(size, 4);
  for (const float sample : samples) {
    const auto value = static_cast<std::int16_t>(std::lround(std::clamp(sample, -1.0F, 1.0F) * 32767));
    number(static_cast<std::uint16_t>(value), 2);
  }
  return out;
}

}  // namespace adam
