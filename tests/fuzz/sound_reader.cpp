#include "som/sound_reader.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>
#include <string>
#include <vector>

#include "som/sound_writer.hpp"

// Metade das vezes estraga um WAV bom, para passar da primeira barreira.
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  std::string bytes(reinterpret_cast<const char*>(data), size);
  if (size > 1 && data[0] % 2 == 0) {
    const std::vector<float> tone(64, 0.5F);
    const auto good = adam::writeSound(tone);
    std::string wav(reinterpret_cast<const char*>(good.data()), good.size());
    for (std::size_t i = 1; i + 1 < size; i += 2) wav[data[i] % wav.size()] = bytes[i + 1];
    bytes = wav;
  }
  const auto clip = adam::readSound(bytes);
  if (clip && (clip->samples.empty() || clip->samples.size() % 2 != 0)) std::abort();
  return 0;
}
