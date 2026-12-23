#include "mixer.hpp"
#include <SDL3/SDL_init.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <memory>
#include <stdexcept>

namespace adam::audio {
namespace {
constexpr SDL_AudioSpec spec{SDL_AUDIO_F32, 2, Mixer::sampleRate};
float gain(float g) {
  if (!std::isfinite(g))
    throw std::invalid_argument("Non-finite gain");
  return std::clamp(g, 0.f, 1.f);
}
void checkPoint(Point p) {
  if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z))
    throw std::invalid_argument("Non-finite position");
}
} // namespace
Mixer::~Mixer() { close(); }
bool Mixer::open() {
  if (stream)
    return true;
  if (!SDL_InitSubSystem(SDL_INIT_AUDIO))
    return false;
  stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec,
                                     pump, this);
  if (stream && SDL_ResumeAudioStreamDevice(stream))
    return true;
  if (stream)
    SDL_DestroyAudioStream(stream);
  stream = nullptr;
  SDL_QuitSubSystem(SDL_INIT_AUDIO);
  return false;
}
void Mixer::close() {
  if (!stream)
    return;
  // SDL waits for the callback. Never hold guard while closing the stream.
  SDL_DestroyAudioStream(stream);
  stream = nullptr;
  SDL_QuitSubSystem(SDL_INIT_AUDIO);
}
void SDLCALL Mixer::pump(void *ctx, SDL_AudioStream *dst, int bytes, int) {
  constexpr int frameBytes = 2 * sizeof(float);
  std::array<float, 1024> out;
  while (bytes > 0) {
    const int frames = std::min(512, 1 + (bytes - 1) / frameBytes);
    static_cast<Mixer *>(ctx)->render(std::span(out).first(frames * 2));
    if (!SDL_PutAudioStreamData(dst, out.data(), frames * frameBytes))
      break;
    bytes -= frames * frameBytes;
  }
}
void Mixer::loadWav(const std::string &key, const std::string &path) {
  SDL_AudioSpec input{};
  Uint8 *raw = nullptr;
  Uint32 bytes = 0;
  if (!SDL_LoadWAV(path.c_str(), &input, &raw, &bytes))
    throw std::runtime_error(path + ": " + SDL_GetError());
  std::unique_ptr<Uint8, decltype(&SDL_free)> src(raw, SDL_free);
  if (bytes > std::numeric_limits<int>::max())
    throw std::length_error(path);
  Uint8 *converted = nullptr;
  int count = 0;
  if (!SDL_ConvertAudioSamples(&input, raw, static_cast<int>(bytes), &spec,
                               &converted, &count))
    throw std::runtime_error(path + ": " + SDL_GetError());
  std::unique_ptr<Uint8, decltype(&SDL_free)> dest(converted, SDL_free);
  if (count <= 0 || count % (2 * sizeof(float)) != 0)
    throw std::invalid_argument("Invalid WAV: " + path);
  Clip data(count / sizeof(float));
  std::memcpy(data.data(), converted, count);
  loadPCM(key, std::move(data));
}
void Mixer::release(const Clip &clip) {
  for (auto &v : voices)
    if (v.clip == &clip)
      v = {};
}
void Mixer::loadPCM(const std::string &key, Clip data) {
  if (key.empty() || data.empty() || data.size() % 2 ||
      !std::all_of(data.begin(), data.end(), [](float x) {
        return std::isfinite(x) && std::abs(x) <= 16.f;
      }))
    throw std::invalid_argument("Invalid stereo clip: " + key);
  std::lock_guard lock(guard);
  auto &clip = clips[key];
  release(clip);
  clip.swap(data);
}
bool Mixer::unload(const std::string &key) {
  std::lock_guard lock(guard);
  auto it = clips.find(key);
  if (it == clips.end())
    return false;
  release(it->second);
  clips.erase(it);
  return true;
}
VoiceId Mixer::play(const std::string &key, const Play &o) {
  if (o.source)
    checkPoint(*o.source);
  if (!std::isfinite(o.pan) || !std::isfinite(o.radius) || o.radius <= 0)
    throw std::invalid_argument("Invalid pan or radius");
  std::lock_guard lock(guard);
  return start(&clips.at(key), {}, o);
}
VoiceId Mixer::playPCM(Clip data, const Play &o) {
  if (data.empty() || data.size() % 2 || !std::isfinite(o.pan) ||
      !std::isfinite(o.radius) || o.radius <= 0 ||
      !std::all_of(data.begin(), data.end(), [](float v) {
        return std::isfinite(v) && std::abs(v) <= 16;
      }))
    throw std::invalid_argument("Invalid generated clip");
  if (o.source)
    checkPoint(*o.source);
  std::lock_guard lock(guard);
  return start(nullptr, std::move(data), o);
}
VoiceId Mixer::start(const Clip *clip, Clip data, const Play &o) {
  auto &bus = groups.try_emplace(o.group, 1.f).first->second;
  for (auto &v : voices)
    if (!v.id) {
      if (!clip) {
        auto &slot = generated[&v - voices.data()];
        slot.swap(data);
        clip = &slot;
      }
      v = {next,     clip,           &bus,
           0,        gain(o.volume), std::clamp(o.pan, -1.f, 1.f),
           o.radius, o.loop,         false,
           o.source};
      if (++next == 0)
        next = 1;
      return v.id;
    }
  return 0;
}
Mixer::Voice *Mixer::lookup(VoiceId id) {
  for (auto &v : voices)
    if (id && v.id == id)
      return &v;
  return nullptr;
}
bool Mixer::active(VoiceId id) const {
  std::lock_guard lock(guard);
  return id && std::any_of(voices.begin(), voices.end(),
                           [&](auto &v) { return v.id == id; });
}
bool Mixer::stop(VoiceId id) {
  std::lock_guard lock(guard);
  if (auto *v = lookup(id)) {
    *v = {};
    return true;
  }
  return false;
}
bool Mixer::pause(VoiceId id, bool flag) {
  std::lock_guard lock(guard);
  if (auto *v = lookup(id)) {
    v->paused = flag;
    return true;
  }
  return false;
}
bool Mixer::volume(VoiceId id, float g) {
  std::lock_guard lock(guard);
  if (auto *v = lookup(id)) {
    v->volume = gain(g);
    return true;
  }
  return false;
}
bool Mixer::position(VoiceId id, Point p) {
  checkPoint(p);
  std::lock_guard lock(guard);
  if (auto *v = lookup(id)) {
    v->source = p;
    return true;
  }
  return false;
}
void Mixer::listener(Point p, float yaw) {
  checkPoint(p);
  if (!std::isfinite(yaw))
    throw std::invalid_argument("Invalid yaw");
  std::lock_guard lock(guard);
  ear = p;
  right = {std::cos(yaw), 0, -std::sin(yaw)};
}
void Mixer::masterVolume(float g) {
  std::lock_guard lock(guard);
  master = gain(g);
}
void Mixer::groupVolume(const std::string &group, float g) {
  std::lock_guard lock(guard);
  groups[group] = gain(g);
}
void Mixer::stopGroup(const std::string &group) {
  std::lock_guard lock(guard);
  auto it = groups.find(group);
  if (it != groups.end())
    for (auto &v : voices)
      if (v.bus == &it->second)
        v = {};
}
void Mixer::render(std::span<float> out) {
  if (out.size() % 2)
    throw std::invalid_argument("Incomplete stereo frame");
  std::fill(out.begin(), out.end(), 0.f);
  std::lock_guard lock(guard);
  for (auto &v : voices) {
    if (!v.id || v.paused)
      continue;
    float a = v.volume * master * (*v.bus), pan = v.pan;
    if (v.source) {
      const double x = double(v.source->x) - ear.x,
                   y = double(v.source->y) - ear.y,
                   z = double(v.source->z) - ear.z;
      const double distance = std::sqrt(x * x + y * y + z * z);
      a *= std::max(0., 1 - distance / v.radius);
      pan = distance > 0 ? static_cast<float>(std::clamp(
                               (x * right.x + z * right.z) / distance, -1., 1.))
                         : 0.f;
    }
    const float left = a * std::min(1.f, 1 - pan),
                r = a * std::min(1.f, 1 + pan);
    const auto &samples = *v.clip;
    for (std::size_t j = 0; j < out.size(); j += 2) {
      float l = samples[v.cursor++], rightSample = samples[v.cursor++];
      if (v.source)
        l = rightSample = (l + rightSample) * .5f;
      out[j] += l * left;
      out[j + 1] += rightSample * r;
      if (v.cursor == samples.size()) {
        if (!v.loop) {
          v = {};
          break;
        }
        v.cursor = 0;
      }
    }
  }
  for (auto &sample : out)
    sample = std::clamp(sample, -1.f, 1.f);
}
} // namespace adam::audio
