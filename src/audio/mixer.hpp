#pragma once
#include <SDL3/SDL_audio.h>
#include <array>
#include <cstdint>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

namespace adam::audio {
using VoiceId = std::uint64_t;
struct Point {
  float x = 0, y = 0, z = 0;
};
struct Play {
  std::string group = "sfx";
  float volume = 1;
  bool loop = false;
  float pan = 0;
  std::optional<Point> source = std::nullopt;
  float radius = 20;
};

// Assets are immutable during playback. Replacing an asset stops its voices.
class Mixer {
public:
  static constexpr int sampleRate = 48000;
  static constexpr std::size_t maxVoices = 64;
  Mixer() = default;
  ~Mixer();
  Mixer(const Mixer &) = delete;
  Mixer &operator=(const Mixer &) = delete;

  // Device lifecycle is controlled by the SDL owner thread.
  bool open();
  void close();
  void loadWav(const std::string &key, const std::string &path);
  void loadPCM(const std::string &key, std::vector<float> stereo);
  bool unload(const std::string &key);
  VoiceId playPCM(std::vector<float> stereo, const Play &options = {});
  VoiceId play(const std::string &key, const Play &options = {});
  bool stop(VoiceId id);
  bool pause(VoiceId id, bool paused = true);
  bool volume(VoiceId id, float gain);
  bool position(VoiceId id, Point p);
  bool active(VoiceId id) const;
  void stopGroup(const std::string &group);
  void groupVolume(const std::string &group, float gain);
  void masterVolume(float gain);
  void listener(Point p, float yawRadians);
  // Offline use only. Overwrites interleaved L/R pairs and advances playback.
  void render(std::span<float> stereo);

private:
  using Clip = std::vector<float>;
  struct Voice {
    VoiceId id = 0;
    const Clip *clip = nullptr;
    const float *bus = nullptr;
    std::size_t cursor = 0;
    float volume = 1, pan = 0, radius = 20;
    bool loop = false, paused = false;
    std::optional<Point> source;
  };
  static void SDLCALL pump(void *, SDL_AudioStream *, int, int);
  std::array<Clip, maxVoices> generated;
  VoiceId start(const Clip *clip, Clip data, const Play &options);
  Voice *lookup(VoiceId id);
  void release(const Clip &clip);
  SDL_AudioStream *stream = nullptr;
  mutable std::mutex guard;
  // unordered_map node addresses survive rehash. Bus nodes are never erased.
  std::unordered_map<std::string, Clip> clips;
  std::unordered_map<std::string, float> groups;
  std::array<Voice, maxVoices> voices{};
  VoiceId next = 1;
  float master = 1;
  Point ear{}, right{1, 0, 0};
};
} // namespace adam::audio
