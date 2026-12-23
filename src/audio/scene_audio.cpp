#include "scene_audio.hpp"
#include "assets/names.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace adam {
void loadSounds(audio::Mixer &mixer, const std::string &dir, const J &scene) {
  if (!scene.isMember("wav"))
    return;
  for (auto &key : scene["wav"].getMemberNames()) {
    auto file = scene["wav"][key].asString();
    check(plainName(file, ".wav"), "invalid WAV path");
    mixer.loadWav(key, dir + "/assets/" + file);
  }
}
void playSounds(audio::Mixer &mixer, const J &state) {
  if (!state.isMember("sounds"))
    return;
  int budget = audio::Mixer::sampleRate * 20;
  for (auto &cmd : state["sounds"]) {
    auto group = cmd.get("group", "sfx").asString();
    if (cmd.get("stop", false).asBool()) {
      mixer.stopGroup(group);
      continue;
    }
    audio::Play options;
    options.group = group;
    options.loop = cmd.get("loop", false).asBool();
    options.volume = cmd.get("volume", 1).asFloat();
    options.pan = cmd.get("pan", 0).asFloat();
    if (!cmd.isMember("wave")) {
      mixer.play(cmd["key"].asString(), options);
      continue;
    }
    auto wave = cmd["wave"].asString();
    double freq = cmd.get("frequency", 440).asDouble(),
           duration = cmd.get("duration", .25).asDouble();
    double attack = cmd.get("attack", .005).asDouble(),
           release = cmd.get("release", .02).asDouble();
    check(freq >= 1 && freq <= 20000 && duration >= .001 && duration <= 10 &&
              attack >= 0 && release >= 0,
          "invalid synth parameters");
    constexpr int rate = audio::Mixer::sampleRate;
    int count = int(duration * rate);
    budget -= count;
    check(budget >= 0, "synth budget exceeded");
    std::vector<float> pcm(count * 2);
    unsigned seed = 42;
    for (int i = 0; i < count; ++i) {
      double t = double(i) / rate, phase = t * freq - std::floor(t * freq);
      double env = std::min({1., attack ? t / attack : 1.,
                             release ? (duration - t) / release : 1.});
      double v;
      if (wave == "sine")
        v = std::sin(2 * std::numbers::pi * phase);
      else if (wave == "square")
        v = phase < .5 ? 1 : -1;
      else if (wave == "triangle")
        v = 1 - 4 * std::abs(phase - .5);
      else if (wave == "saw")
        v = phase * 2 - 1;
      else if (wave == "noise") {
        seed = 1664525u * seed + 1013904223u;
        v = (seed >> 8) / 8388608. - 1;
      } else
        throw std::invalid_argument("unknown synth wave");
      pcm[2 * i] = pcm[2 * i + 1] = float(v * env);
    }
    mixer.playPCM(std::move(pcm), options);
  }
}
} // namespace adam
