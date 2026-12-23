#include "audio.hpp"
#include "assets.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <numbers>

namespace adam {
namespace {
constexpr int rate = 48000, framesPerStep = rate / 60, trackCount = 48;
// Músicas tocam direto do disco: 256 KB de OGG já viram uns 5 MB decodificados.
constexpr size_t streamFrom = 256 * 1024;

double number(const J &sound, const char *key, double other, double low, double high) {
  const auto it = sound.find(key);
  if (it == sound.end())
    return other;
  check(it->is_number() && *it >= low && *it <= high,
        std::string("som: ") + key + " precisa ser um número de " + dump(low) + " a " +
            dump(high));
  return it->get<double>();
}
std::string word(const J &sound, const char *key, const char *other) {
  const auto it = sound.find(key);
  if (it == sound.end())
    return other;
  check(it->is_string() && !it->empty(), std::string("som: ") + key + " precisa ser texto");
  return *it;
}
bool flag(const J &sound, const char *key) { return sound.value(key, J(false)) == true; }
} // namespace

Audio::Audio(fs::path where, bool speakers, const fs::path &record)
    : assets(std::move(where)) {
  check(MIX_Init(), SDL_GetError());
  const SDL_AudioSpec spec{SDL_AUDIO_F32, 2, rate};
  if (speakers) {
    mixer = MIX_CreateMixerDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec);
    device = mixer != nullptr;
    if (!device)
      std::cerr << "sem som: " << SDL_GetError() << '\n';
  }
  if (!mixer)
    mixer = MIX_CreateMixer(&spec);
  check(mixer, SDL_GetError());
  for (int n = 0; n < trackCount; ++n)
    tracks.push_back(MIX_CreateTrack(mixer));
  if (!record.empty()) {
    wav.open(record, std::ios::binary);
    header();
    check(wav.good(), "não foi possível gravar " + textOf(record));
  }
  // Carrega antes da partida: som ilegível aparece logo e nada engasga no meio do jogo.
  std::error_code none;
  for (const auto &entry : fs::directory_iterator(assets, none)) {
    const auto name = textOf(entry.path().filename());
    for (const char *extension : {".wav", ".ogg", ".mp3", ".flac"})
      if (name.ends_with(extension))
        clip(name);
  }
}
Audio::~Audio() {
  if (wav.is_open()) {
    wav.seekp(0);
    header();
  }
  MIX_DestroyMixer(mixer); // leva as trilhas junto
  for (const auto &list : {clips, tones})
    for (const auto &[_, audio] : list)
      MIX_DestroyAudio(audio);
  MIX_Quit();
}
// WAV PCM de 16 bits, estéreo. Reescrito no fim com o tamanho certo.
void Audio::header() {
  auto put = [&](std::uint32_t value, int bytes) {
    for (int n = 0; n < bytes; ++n)
      wav.put(char(value >> (8 * n)));
  };
  const auto size = std::uint32_t(recorded * 4);
  wav << "RIFF";
  put(36 + size, 4);
  wav << "WAVEfmt ";
  put(16, 4), put(1, 2), put(2, 2), put(rate, 4), put(rate * 4, 4), put(4, 2), put(16, 2);
  wav << "data";
  put(size, 4);
}
MIX_Audio *Audio::clip(const std::string &key) {
  if (const auto found = clips.find(key); found != clips.end())
    return found->second;
  const auto file = findAsset(assets, key, {".wav", ".ogg", ".mp3", ".flac"});
  check(!file.empty(), "som não encontrado em assets/: " + key);
  const auto name = textOf(file.filename());
  if (name != key)
    return clip(name);
  // Sem ninguém ouvindo, basta conferir que o arquivo abre.
  const bool decode = (device || wav.is_open()) && fs::file_size(file) < streamFrom;
  auto *audio = MIX_LoadAudio(mixer, textOf(file).c_str(), decode);
  check(audio, "som ilegível: " + name + ": " + SDL_GetError());
  return clips[name] = audio;
}
MIX_Audio *Audio::tone(const J &sound) {
  const auto wave = word(sound, "wave", "triangle");
  const double hz = number(sound, "frequency", 440, 1, 20000),
               seconds = number(sound, "duration", .12, .001, 10),
               attack = number(sound, "attack", .005, 0, 10),
               release = number(sound, "release", .05, 0, 10);
  const auto key = dump(J{wave, hz, seconds, attack, release});
  if (const auto found = tones.find(key); found != tones.end())
    return found->second;
  std::vector<float> samples(size_t(std::lround(seconds * rate)));
  std::uint32_t noise = 1;
  for (size_t n = 0; n < samples.size(); ++n) {
    const double t = double(n) / rate, phase = t * hz - std::floor(t * hz);
    double v = 0;
    if (wave == "sine")
      v = std::sin(phase * 2 * std::numbers::pi);
    else if (wave == "triangle")
      v = 1 - 4 * std::abs(phase - .5);
    else if (wave == "square")
      v = phase < .5 ? 1 : -1;
    else if (wave == "saw")
      v = 2 * phase - 1;
    else if (wave == "noise") {
      noise = noise * 1664525u + 1013904223u;
      v = double(noise) / 2147483648. - 1;
    } else
      fail("som: onda desconhecida: " + wave +
           " (use sine, triangle, square, saw ou noise)");
    const double in = attack > 0 ? t / attack : 1,
                 out = release > 0 ? (seconds - t) / release : 1;
    samples[n] = float(v * std::clamp(std::min(in, out), 0., 1.));
  }
  if (tones.size() >= 128) { // frequências variando a cada passo não acumulam
    for (const auto &[_, audio] : tones)
      MIX_DestroyAudio(audio); // quem ainda toca segura a própria referência
    tones.clear();
  }
  const SDL_AudioSpec spec{SDL_AUDIO_F32, 1, rate};
  auto *audio = MIX_LoadRawAudio(mixer, samples.data(), samples.size() * sizeof(float), &spec);
  check(audio, SDL_GetError());
  return tones[key] = audio;
}
void Audio::play(const J &sound) {
  const auto group = word(sound, "group", "sfx");
  const auto fade = Sint64(number(sound, "fade", 0, 0, 60) * 1000);
  if (flag(sound, "stop")) {
    if (sound.contains("group"))
      MIX_StopTag(mixer, group.c_str(), fade);
    else
      MIX_StopAllTracks(mixer, fade);
    return;
  }
  const float volume = float(number(sound, "volume", 1, 0, 1)),
              pan = float(number(sound, "pan", 0, -1, 1)),
              pitch = float(number(sound, "pitch", 1, .1, 10));
  if (!sound.contains("key") && !sound.contains("wave")) {
    check(sound.contains("gain"), "som: informe key, wave, gain ou stop");
    gains[group] = float(number(sound, "gain", 1, 0, 1));
    MIX_SetTagGain(mixer, group.c_str(), gains[group]);
    return;
  }
  auto *audio = sound.contains("key") ? clip(word(sound, "key", "")) : tone(sound);
  if (!device && !wav.is_open())
    return; // ninguém ouve; o pedido já foi conferido
  const auto free = std::find_if(tracks.begin(), tracks.end(), [](MIX_Track *t) {
    return !MIX_TrackPlaying(t) && !MIX_TrackPaused(t);
  });
  if (free == tracks.end())
    return;
  auto *track = *free;
  MIX_UntagTrack(track, nullptr);
  MIX_TagTrack(track, group.c_str());
  MIX_SetTrackAudio(track, audio);
  const auto gain = gains.find(group);
  MIX_SetTrackGain(track, gain == gains.end() ? 1 : gain->second);
  // O volume da voz vai no balanço; o ganho da trilha fica para o grupo.
  const MIX_StereoGains sides{volume * std::min(1.f, 1 - pan),
                              volume * std::min(1.f, 1 + pan)};
  MIX_SetTrackStereo(track, &sides);
  MIX_SetTrackFrequencyRatio(track, pitch);
  const auto options = SDL_CreateProperties();
  SDL_SetNumberProperty(options, MIX_PROP_PLAY_LOOPS_NUMBER, flag(sound, "loop") ? -1 : 0);
  SDL_SetNumberProperty(options, MIX_PROP_PLAY_FADE_IN_MILLISECONDS_NUMBER, fade);
  const bool ok = MIX_PlayTrack(track, options);
  SDL_DestroyProperties(options);
  check(ok, SDL_GetError());
}
void Audio::step(const J &state) {
  if (const auto sounds = state.find("sounds"); sounds != state.end())
    for (const auto &sound : *sounds)
      play(sound);
  if (device || !wav.is_open())
    return;
  float samples[framesPerStep * 2]{};
  MIX_Generate(mixer, samples, sizeof samples);
  for (float v : samples) {
    const auto pcm = std::int16_t(std::lround(std::clamp(v, -1.f, 1.f) * 32767));
    wav.put(char(pcm & 255));
    wav.put(char((pcm >> 8) & 255));
  }
  recorded += framesPerStep;
}
void Audio::silence() { MIX_StopAllTracks(mixer, 0); }
} // namespace adam
