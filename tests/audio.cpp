#include "audio/mixer.hpp"
#include "audio/scene_audio.hpp"
#include <SDL3/SDL.h>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace adam::audio;
namespace {
void expect(bool condition, const char *message) {
  if (!condition)
    throw std::runtime_error(message);
}
void closeTo(float a, float b) {
  expect(std::abs(a - b) < .0001f, "Unexpected sample");
}
struct Fixture {
  std::filesystem::path path =
      std::filesystem::temp_directory_path() /
      ("adam-" + std::to_string(SDL_GetPerformanceCounter()) + ".wav");
  Fixture() {
    // PCM16 mono at 48000 Hz. Samples +0.5 and -0.5.
    const unsigned char file[] = {
        'R', 'I', 'F', 'F', 40, 0,   0, 0, 'W', 'A', 'V', 'E',
        'f', 'm', 't', ' ', 16, 0,   0, 0, 1,   0,   1,   0,
        128, 187, 0,   0,   0,  119, 1, 0, 2,   0,   16,  0,
        'd', 'a', 't', 'a', 4,  0,   0, 0, 0,   64,  0,   192};
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char *>(file), sizeof file);
    expect(out.good(), "WAV fixture");
  }
  ~Fixture() {
    std::error_code err;
    std::filesystem::remove(path, err);
  }
};
} // namespace
int main() try {
  Mixer m;
  Fixture file;
  m.loadWav("step", file.path.string());
  auto id = m.play("step");
  std::array<float, 6> pcm;
  m.render(pcm);
  closeTo(pcm[0], .5f);
  closeTo(pcm[1], .5f);
  closeTo(pcm[2], -.5f);
  closeTo(pcm[4], 0);
  expect(!m.active(id) && !m.stop(id), "expired handle");
  m.loadPCM("bell", {1, 1, .5, .5});
  id =
      m.play("bell", {.group = "music", .volume = .5, .loop = true, .pan = -1});
  m.masterVolume(.5);
  m.groupVolume("music", .5);
  m.render(pcm);
  closeTo(pcm[0], .125);
  closeTo(pcm[1], 0);
  closeTo(pcm[4], .125);
  expect(m.pause(id), "pause");
  m.render(pcm);
  closeTo(pcm[0], 0);
  expect(m.pause(id, false) && m.volume(id, 1), "unpause");
  m.render(pcm);
  closeTo(pcm[0], .125);
  m.masterVolume(1);
  m.stopGroup("music");
  expect(!m.active(id), "stop group");
  id = m.play("bell", {.loop = true, .source = Point{5, 0, 0}, .radius = 10});
  m.render(pcm);
  closeTo(pcm[0], 0);
  closeTo(pcm[1], .5);
  m.listener({}, 3.14159265f);
  m.render(pcm);
  closeTo(pcm[0], .25);
  closeTo(pcm[1], 0);
  expect(m.position(id, {0, 10, 0}), "move");
  m.render(pcm);
  closeTo(pcm[0], 0);
  closeTo(pcm[1], 0);
  m.loadPCM("bell", {1, 1});
  expect(!m.active(id), "reload old clip");
  for (std::size_t i = 0; i < Mixer::maxVoices; i++)
    expect(m.play("bell", {.loop = true}) != 0, "capacity");
  expect(!m.play("bell"), "voice limit");
  m.render(pcm);
  closeTo(pcm[0], 1);
  expect(m.unload("bell") && !m.unload("bell"), "unload");
  m.render(pcm);
  closeTo(pcm[0], 0);
  bool invalid = false;
  try {
    m.loadPCM("bad", {1, std::numeric_limits<float>::quiet_NaN()});
  } catch (const std::invalid_argument &) {
    invalid = true;
  }
  expect(invalid, "nonfinite");
  {
    Mixer synth;
    adam::J scene, cmd;
    cmd["wave"] = "square";
    cmd["duration"] = .01;
    cmd["attack"] = .001;
    cmd["release"] = .001;
    cmd["loop"] = true;
    cmd["group"] = "motor";
    scene["sounds"].append(cmd);
    adam::playSounds(synth, scene);
    std::array<float, 1000> samples{};
    synth.render(samples);
    closeTo(samples[0], 0);
    closeTo(samples[96], 1);
    closeTo(samples[960], 0);
    closeTo(samples[980], samples[20]);
    synth.stopGroup("motor");
    synth.render(samples);
    closeTo(samples[96], 0);
  }
  SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER, "dummy", SDL_HINT_OVERRIDE);
  id = m.play("step");
  expect(m.open(), "SDL dummy device");
  for (int i = 0; i < 100 && m.active(id); i++)
    SDL_Delay(10);
  expect(!m.active(id), "callback drained");
  m.close();
  SDL_Quit();
  return 0;
} catch (const std::exception &e) {
  std::cerr << e.what() << " / " << SDL_GetError() << '\n';
  return 1;
}
