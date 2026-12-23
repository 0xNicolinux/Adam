#include "audio.hpp"
#include "assets.hpp"
#include <algorithm>
#include <atomic>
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

// Atraso com realimentação e filtro: quatro em paralelo viram uma sala.
struct Comb {
  std::vector<float> line;
  size_t at = 0;
  float low = 0;
  explicit Comb(size_t n) : line(n) {}
  float step(float in) {
    const float out = line[at];
    low += (out - low) * .55f;
    line[at] = in + low * .8f;
    at = (at + 1) % line.size();
    return out;
  }
};
} // namespace

struct Master {
  std::vector<float> wet; // o que cada grupo manda para a sala neste bloco
  std::vector<Comb> rooms[2]{{Comb(1557), Comb(1949), Comb(2381), Comb(2819)},
                             {Comb(1597), Comb(1913), Comb(2437), Comb(2767)}};
  float gain = 1;
  static void SDLCALL mix(void *self, MIX_Mixer *, const SDL_AudioSpec *, float *pcm, int count) {
    auto &m = *static_cast<Master *>(self);
    m.wet.resize(size_t(count));
    for (int n = 0; n + 1 < count; n += 2) {
      float peak = 0;
      for (int side = 0; side < 2; ++side) {
        float room = 0;
        for (auto &comb : m.rooms[side])
          room += comb.step(m.wet[size_t(n + side)]);
        pcm[n + side] += room * .15f;
        peak = std::max(peak, std::abs(pcm[n + side]));
      }
      // Limite: baixa na hora em que passaria do máximo e volta em um décimo de segundo.
      m.gain = std::min(m.gain + (1 - m.gain) / (rate * .1f), .98f / std::max(peak, .98f));
      pcm[n] *= m.gain, pcm[n + 1] *= m.gain;
    }
    std::fill(m.wet.begin(), m.wet.end(), 0.f);
  }
};

struct Bus {
  Master &master;
  MIX_Group *group;
  // Pedidos do jogo; o som chega neles aos poucos, sem estalo.
  std::atomic<float> user{1}, gain{1}, muffle{0}, echo{0}, duck{1}, recover{.5f};
  float g = 1, m = 0, e = 0, dip = 1, low[4]{};
  Bus(Master &master, MIX_Mixer *mixer) : master(master), group(MIX_CreateGroup(mixer)) {
    check(group, SDL_GetError());
    MIX_SetGroupPostMixCallback(group, mix, this);
  }
  static void SDLCALL mix(void *self, MIX_Group *, const SDL_AudioSpec *, float *pcm, int count) {
    auto &b = *static_cast<Bus *>(self);
    if (b.master.wet.size() < size_t(count))
      b.master.wet.resize(size_t(count));
    constexpr float slew = 1 / (rate * .02f);
    b.dip = std::min(b.dip, b.duck.exchange(1));
    const float up = 1 / (rate * std::max(.01f, b.recover.load()));
    // De 18 kHz, que ninguém nota, a 300 Hz, como quem ouve debaixo d'água.
    const float hz = 18000 * std::pow(300.f / 18000, b.muffle.load());
    const float keep = 1 - std::exp(-2 * std::numbers::pi_v<float> * hz / rate);
    for (int n = 0; n + 1 < count; n += 2) {
      b.dip = std::min(1.f, b.dip + up);
      b.g += (b.user * b.gain * b.dip - b.g) * slew;
      b.m += ((b.muffle > 0 ? 1.f : 0.f) - b.m) * slew;
      b.e += (b.echo - b.e) * slew;
      for (int side = 0; side < 2; ++side) {
        float &v = pcm[n + side], &a = b.low[side], &c = b.low[side + 2];
        a += (v - a) * keep;
        c += (a - c) * keep;
        v = (v + (c - v) * b.m) * b.g;
        b.master.wet[size_t(n + side)] += v * b.e;
      }
    }
  }
};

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
  master = std::make_unique<Master>();
  MIX_SetPostMixCallback(mixer, Master::mix, master.get());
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
  const double vary = number(sound, "vary", 0, 0, 1);
  const float volume = float(number(sound, "volume", 1, 0, 1) * (1 - vary / 2 * (1 + roll()) / 2)),
              pan = float(number(sound, "pan", 0, -1, 1)),
              pitch = float(number(sound, "pitch", 1, .1, 10) * std::exp2(vary * roll()));
  if (sound.contains("duck")) {
    auto &b = bus(group);
    b.recover = float(number(sound, "hold", .5, .01, 10));
    b.duck = float(number(sound, "duck", 1, 0, 1));
    return;
  }
  check(sound.contains("key") || sound.contains("wave"), "som: informe key, wave, duck ou stop");
  // Uma lista de sons sorteia um, sem repetir o anterior.
  auto name = sound.contains("key") ? sound["key"] : J();
  if (name.is_array()) {
    check(!name.empty(), "som: a lista de sons está vazia");
    for (const auto &each : name)
      clip(word({{"key", each}}, "key", ""));
    const auto list = dump(name);
    size_t pick = size_t((roll() + 1) / 2 * double(name.size())) % name.size();
    if (const auto before = last.find(list); before != last.end() && before->second == pick)
      pick = (pick + 1) % name.size();
    last[list] = pick;
    name = J(name[pick]);
  }
  auto *audio = name.is_null() ? tone(sound) : clip(word({{"key", name}}, "key", ""));
  const auto limit = size_t(number(sound, "max", 6, 1, trackCount));
  if (!device && !wav.is_open())
    return; // ninguém ouve; o pedido já foi conferido
  // O mesmo som duas vezes no mesmo passo só ficaria mais alto; muitos de uma vez, também.
  const auto id = name.is_null() ? word(sound, "wave", "") + dump(sound.value("frequency", J(440)))
                                 : name.get<std::string>();
  if (std::find(started.begin(), started.end(), id) != started.end())
    return;
  started.push_back(id);
  auto &same = voices[id];
  std::erase_if(same, [](const auto &v) { return !MIX_TrackPlaying(v.first); });
  if (same.size() >= limit) {
    MIX_StopTrack(same.front().first, rate / 100); // cala o mais antigo sem estalo
    same.erase(same.begin());
  }
  const auto free = std::find_if(tracks.begin(), tracks.end(), [](MIX_Track *t) {
    return !MIX_TrackPlaying(t) && !MIX_TrackPaused(t);
  });
  if (free == tracks.end())
    return;
  auto *track = *free;
  MIX_UntagTrack(track, nullptr);
  MIX_TagTrack(track, group.c_str());
  MIX_SetTrackAudio(track, audio);
  MIX_SetTrackGroup(track, bus(group).group);
  for (auto &[_, list] : voices) // a trilha pode ter sido de outro som
    std::erase_if(list, [&](const auto &v) { return v.first == track; });
  voices[id].emplace_back(track, steps);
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
Bus &Audio::bus(const std::string &group) {
  auto &b = buses[group];
  if (!b) {
    check(buses.size() <= 32, "som: mais de 32 grupos");
    b = std::make_unique<Bus>(*master, mixer);
  }
  return *b;
}
double Audio::roll() {
  dice = dice * 1664525u + 1013904223u;
  return double(dice >> 8) / double(1 << 23) - 1;
}
// s.loops = {id = {key= ou layers={nome=volume}, volume, pitch, pan, group, fade, from}} e
// s.mix = {grupo = {gain, muffle, echo}}: o som segue o estado, inclusive depois de um load.
void Audio::follow(const J &state) {
  if (const auto mix = state.find("mix"); mix != state.end() && mix->is_object())
    for (const auto &[group, wanted] : mix->items()) {
      if (!wanted.is_object())
        continue; // o jogo pode usar o nome para outra coisa
      auto &b = bus(group);
      b.gain = float(number(wanted, "gain", 1, 0, 1));
      b.muffle = float(number(wanted, "muffle", 0, 0, 1));
      b.echo = float(number(wanted, "echo", 0, 0, 1));
    }
  // Preferências do jogador, por cima do que o jogo pede.
  const J none = J::object(), *settings = lookup(state, "persist.settings");
  const J &mine = settings && settings->is_object() ? *settings : none;
  const auto volumes = mine.value("volumes", J::object());
  for (auto &[group, b] : buses)
    b->user = float(number(mine, "sound", 1, 0, 1) *
                    (volumes.is_object() ? number(volumes, group.c_str(), 1, 0, 1) : 1));
  const bool heard = device || wav.is_open();
  for (auto &[_, loop] : loops)
    loop.gone = true;
  const auto all = state.find("loops");
  if (all != state.end() && all->is_object())
    for (const auto &[id, wanted] : all->items()) {
      check(wanted.is_object(), "som: s.loops." + id + " precisa ser {key=...} ou {layers=...}");
      J layers = wanted.value("layers", J::object());
      if (layers.empty())
        layers = J{{word(wanted, "key", ""), 1}};
      check(layers.is_object(), "som: layers é {nome=volume}");
      const float volume = float(number(wanted, "volume", 1, 0, 1)),
                  pan = float(number(wanted, "pan", 0, -1, 1)),
                  pitch = float(number(wanted, "pitch", 1, .1, 10)),
                  fade = float(number(wanted, "fade", .5, 0, 60));
      const double from = number(wanted, "from", 0, 0, 3600);
      const auto group = word(wanted, "group", "music");
      for (const auto &[key, _] : layers.items())
        clip(key), number(layers, key.c_str(), 1, 0, 1);
      if (!heard)
        continue;
      auto &loop = loops[id];
      // Outra música com o mesmo nome: a antiga some aos poucos com nome próprio.
      if (!loop.layers.empty() && std::none_of(loop.layers.begin(), loop.layers.end(), [&](const auto &l) {
            return layers.contains(l.first);
          })) {
        auto old = std::move(loop);
        old.gone = true;
        loops[id + "\x1f" + std::to_string(steps)] = std::move(old);
        loop = {};
      }
      loop.gone = false, loop.fade = fade, loop.group = group;
      auto &b = bus(group);
      MIX_LockMixer(mixer); // as camadas entram no mesmo instante
      Sint64 position = 0;
      for (const auto &[_, layer] : loop.layers)
        if (layer.track)
          position = std::max(position, MIX_GetTrackPlaybackPosition(layer.track));
      const bool fresh = loop.layers.empty();
      std::string trouble;
      for (const auto &[key, _] : layers.items()) {
        auto &layer = loop.layers[key];
        if (layer.track)
          continue;
        if (idle.empty())
          idle.push_back(MIX_CreateTrack(mixer));
        layer.track = idle.back();
        idle.pop_back();
        auto *audio = clip(key);
        SDL_AudioSpec spec{SDL_AUDIO_F32, 2, rate};
        MIX_GetAudioFormat(audio, &spec);
        MIX_SetTrackAudio(layer.track, audio);
        MIX_SetTrackGroup(layer.track, b.group);
        MIX_UntagTrack(layer.track, nullptr);
        const MIX_StereoGains quiet{0, 0};
        MIX_SetTrackStereo(layer.track, &quiet);
        const auto options = SDL_CreateProperties();
        SDL_SetNumberProperty(options, MIX_PROP_PLAY_LOOPS_NUMBER, -1);
        SDL_SetNumberProperty(options, MIX_PROP_PLAY_START_FRAME_NUMBER, fresh ? 0 : position);
        SDL_SetNumberProperty(options, MIX_PROP_PLAY_LOOP_START_FRAME_NUMBER, Sint64(from * spec.freq));
        if (!MIX_PlayTrack(layer.track, options))
          trouble = SDL_GetError();
        SDL_DestroyProperties(options);
        layer.now = fresh && fade == 0 ? 1 : 0;
      }
      for (auto &[key, layer] : loop.layers) {
        const float to = layers.contains(key) ? float(number(layers, key.c_str(), 1, 0, 1)) * volume : 0;
        const float by = fade > 0 ? 1 / (fade * 60) : 1;
        layer.now += std::clamp(to - layer.now, -by, by);
        layer.pan = pan;
        const MIX_StereoGains sides{layer.now * std::min(1.f, 1 - pan), layer.now * std::min(1.f, 1 + pan)};
        MIX_SetTrackStereo(layer.track, &sides);
        MIX_SetTrackFrequencyRatio(layer.track, pitch);
      }
      MIX_UnlockMixer(mixer);
      check(trouble.empty(), "som: " + trouble);
    }
  for (auto it = loops.begin(); it != loops.end();) {
    auto &loop = it->second;
    bool quiet = loop.gone;
    if (loop.gone)
      for (auto &[_, layer] : loop.layers) {
        layer.now = std::max(0.f, layer.now - (loop.fade > 0 ? 1 / (loop.fade * 60) : 1));
        quiet = quiet && layer.now == 0;
        const MIX_StereoGains sides{layer.now * std::min(1.f, 1 - layer.pan),
                                    layer.now * std::min(1.f, 1 + layer.pan)};
        MIX_SetTrackStereo(layer.track, &sides);
      }
    if (!quiet) {
      ++it;
      continue;
    }
    for (auto &[_, layer] : loop.layers) {
      MIX_StopTrack(layer.track, 0);
      idle.push_back(layer.track);
    }
    it = loops.erase(it);
  }
}
void Audio::step(const J &state) {
  ++steps;
  started.clear();
  follow(state);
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
void Audio::silence() {
  MIX_StopAllTracks(mixer, 0);
  for (auto &[_, loop] : loops)
    for (auto &[key, layer] : loop.layers)
      if (layer.track)
        idle.push_back(layer.track);
  loops.clear(); // o próximo passo recomeça o que o estado pedir
}
} // namespace adam
