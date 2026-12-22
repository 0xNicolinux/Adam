#include "scene_audio.hpp"
#include "assets/names.hpp"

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
    mixer.play(cmd["key"].asString(), options);
  }
}
} // namespace adam
