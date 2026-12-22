#include "synth.hpp"
#include <SDL3/SDL.h>
#include <cmath>
#include <random>

namespace adam::audio {
void Speaker::open() {
  if (stream || !SDL_InitSubSystem(SDL_INIT_AUDIO))
    return;
  SDL_AudioSpec spec{SDL_AUDIO_F32, 1, 48000};
  stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec,
                                     nullptr, nullptr);
  if (stream)
    SDL_ResumeAudioStreamDevice(stream);
}
void Speaker::close() {
  if (stream)
    SDL_DestroyAudioStream(stream);
  stream = nullptr;
}
int Speaker::queued() const {
  return stream ? SDL_GetAudioStreamQueued(stream) : 0;
}
void Speaker::put(const float *samples, int count) {
  if (stream)
    SDL_PutAudioStreamData(stream, samples, count * int(sizeof(float)));
}
void ToneSynth::step(Speaker &speaker, int hz, double tone) {
  if (!speaker)
    return;
  if (hz) {
    effect = hz;
    remaining = 2400;
  }
  if (!remaining && !tone)
    return;
  if (speaker.queued() > 16000)
    return;
  float samples[800]{};
  for (float &sample : samples) {
    if (tone > 0) {
      phase = std::fmod(phase + tone * 6.283185307 / 48000, 6.283185307);
      sample = .044 * std::sin(phase) + .019 * std::sin(phase * 2) +
               .012 * std::sin(phase * 5);
    }
    if (remaining > 0) {
      sample +=
          .14 *
          std::sin((2400 - remaining) * double(effect) * 6.283185307 / 48000) *
          (remaining / 2400.);
      --remaining;
    }
  }
  speaker.put(samples, 800);
}
void burst(Speaker &speaker, bool blast, int hz) {
  if (!speaker)
    return;
  std::mt19937 rng(hz);
  float samples[10000];
  for (int i = 0; i < 10000; i++) {
    float env = 1 - i * .0001f;
    samples[i] =
        env * env *
        (blast ? (.36f * (float(rng() % 200) / 100 - 1) + .23f * sin(i * .01f))
               : .17f * sin(i * hz * .0001309f));
  }
  speaker.put(samples, 10000);
}
} // namespace adam::audio
