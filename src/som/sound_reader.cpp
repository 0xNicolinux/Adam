#include "som/sound_reader.hpp"

#include <miniaudio.h>

#include <cstddef>
#include <expected>
#include <string_view>

#include "base/error.hpp"

namespace adam {

Result<Recording> readSound(std::string_view bytes) {
  constexpr std::size_t longest = std::size_t{soundRate} * 60 * 20;
  constexpr std::size_t chunk = 16384;
  const ma_decoder_config config = ma_decoder_config_init(ma_format_s16, 2, soundRate);
  ma_decoder decoder;
  if (ma_decoder_init_memory(bytes.data(), bytes.size(), &config, &decoder) != MA_SUCCESS) {
    return std::unexpected(Error{"não é um som WAV, FLAC ou MP3"});
  }
  Recording clip;
  bool whole = false;
  while (!whole && clip.frames() <= longest) {
    const std::size_t before = clip.samples.size();
    clip.samples.resize(before + (chunk * 2));
    ma_uint64 got = 0;
    const ma_result result = ma_decoder_read_pcm_frames(&decoder, &clip.samples[before], chunk, &got);
    clip.samples.resize(before + (static_cast<std::size_t>(got) * 2));
    whole = result != MA_SUCCESS || got == 0;
  }
  ma_decoder_uninit(&decoder);
  if (!whole) return std::unexpected(Error{"o som passa de 20 minutos"});
  if (clip.samples.empty()) return std::unexpected(Error{"o som está vazio ou estragado"});
  clip.samples.shrink_to_fit();
  return clip;
}

}  // namespace adam
