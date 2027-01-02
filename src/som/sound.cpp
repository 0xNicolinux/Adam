#include "som/sound.hpp"

#include <miniaudio.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <numbers>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/asset.hpp"
#include "base/error.hpp"
#include "estado/schema.hpp"
#include "estado/services.hpp"
#include "estado/world.hpp"
#include "som/mixer.hpp"
#include "som/sound_reader.hpp"

namespace adam {
namespace {

// A partir de quantos bytes um arquivo é preparado à parte.
constexpr std::size_t large = std::size_t{1} << 18U;

using Loaded = Result<std::shared_ptr<const Recording>>;

Loaded decode(const std::string& name, const std::string& bytes) {
  auto clip = readSound(bytes);
  if (!clip) return std::unexpected(Error{std::move(clip).error().message, name});
  return std::make_shared<const Recording>(*std::move(clip));
}

template <class T>
T fieldIn(const World& world, EntityId id, std::string_view name) {
  const auto field = world.schema().field(name);
  if (!field) throw std::logic_error("faltam os componentes de som");
  return world.read<T>(id, *field);
}

float numberIn(const World& world, EntityId id, std::string_view name) {
  return static_cast<float>(fieldIn<double>(world, id, name));
}

Vec3 minus(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
float dotOf(Vec3 a, Vec3 b) { return (a.x * b.x) + (a.y * b.y) + (a.z * b.z); }

// Quem ouve: a câmera. Em 2D ela está longe do plano do jogo, então vale o ponto para onde olha.
struct Ear {
  Vec3 at, right;
};

Ear earOf(const World& world) {
  const Vec3 eye = stateField<Vec3>(world, "eye");
  const Vec3 toward = stateField<Vec3>(world, "toward");
  const Vec3 ahead = minus(toward, eye);
  const float flat = std::hypot(ahead.x, ahead.z);
  return {.at = stateField<double>(world, "lens") > 0 ? eye : toward,
          .right = flat > 0 ? Vec3{-ahead.z / flat, 0, ahead.x / flat} : Vec3{1, 0, 0}};
}

// O volume cai até sumir na distância earshot, e cada ouvido recebe a parte do lado dele.
void place(Tone& tone, const Ear& ear, Vec3 at, float earshot) {
  const Vec3 away = minus(at, ear.at);
  const float distance = std::sqrt(dotOf(away, away));
  const float near = std::clamp(1 - (distance / earshot), 0.0F, 1.0F);
  // De muito perto não há lado: ele não pula de um ouvido para o outro.
  const float side = dotOf(away, ear.right) / std::max(distance, 1.0F);
  const float angle = ((side * 0.85F) + 1) * std::numbers::pi_v<float> / 4;
  tone.left = near * near * std::cos(angle) * std::numbers::sqrt2_v<float>;
  tone.right = near * near * std::sin(angle) * std::numbers::sqrt2_v<float>;
  tone.narrow = true;
}

Result<Channel> channelOf(std::string_view name, const std::string& audio) {
  if (name == "effects") return Channel::effects;
  if (name == "music") return Channel::music;
  if (name == "voice") return Channel::voice;
  return std::unexpected(Error{std::format("channel é effects, music ou voice; recebeu {}", name), audio});
}

float volumeIn(const World& world, std::string_view name) {
  // O ouvido percebe melhor assim: metade do botão soa como metade.
  const auto value = static_cast<float>(std::clamp(stateField<double>(world, name), 0.0, 1.0));
  return value * value;
}

}  // namespace

struct Sound::Impl {
  explicit Impl(ReadAsset from) : read(std::move(from)) {}
  Impl(const Impl&) = delete;
  Impl& operator=(const Impl&) = delete;
  ~Impl() {
    if (playing) ma_device_uninit(&device);
  }

  static void fill(ma_device* from, void* out, const void* /*in*/, ma_uint32 frames) {
    auto& self = *static_cast<Impl*>(from->pUserData);
    const std::scoped_lock lock(self.busy);
    const std::span<float> samples(static_cast<float*>(out), std::size_t{frames} * 2);
    if (self.paused) {
      std::ranges::fill(samples, 0.0F);
    } else {
      self.mixer.render(samples);
    }
  }

  void open() {
    ma_device_config config = ma_device_config_init(ma_device_type_playback);
    config.playback.format = ma_format_f32;
    config.playback.channels = 2;
    config.sampleRate = soundRate;
    config.periodSizeInMilliseconds = 10;
    config.dataCallback = fill;
    config.pUserData = this;
    if (ma_device_init(nullptr, &config, &device) != MA_SUCCESS) return;
    playing = true;
    if (ma_device_start(&device) == MA_SUCCESS) return;
    ma_device_uninit(&device);
    playing = false;
  }

  std::shared_ptr<const Recording> takeEarly(const std::string& name) {
    const std::scoped_lock lock(ahead);
    const auto found = early.extract(name);
    return found ? found.mapped() : nullptr;
  }

  // O som pedido. Quem não veio adiantado é lido e preparado à parte, porque uma música longa leva parte de
  // um segundo: até lá vem vazio, a não ser que now peça para esperar.
  Result<std::shared_ptr<const Recording>> clip(const std::string& name, bool now) {
    if (const auto known = clips.find(name); known != clips.end()) return known->second;
    if (const auto waiting = coming.find(name); waiting != coming.end()) {
      if (!now && waiting->second.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
        return nullptr;
      Loaded loaded = waiting->second.get();
      coming.erase(waiting);
      if (loaded) clips.emplace(name, *loaded);
      return loaded;
    }
    if (auto ready = takeEarly(name)) return clips.emplace(name, std::move(ready)).first->second;
    if (!now && playing) {
      coming.emplace(name, std::async(std::launch::async, [this, name]() -> Loaded {
                       const auto bytes = read(name);
                       return bytes ? decode(name, *bytes) : std::unexpected(bytes.error());
                     }));
      return nullptr;
    }
    const auto bytes = read(name);
    if (!bytes) return std::unexpected(bytes.error());
    Loaded loaded = decode(name, *bytes);
    if (loaded) clips.emplace(name, *loaded);
    return loaded;
  }

  Result<std::vector<Held>> held(const World& world, const Ear& ear) {
    std::vector<Held> out;
    const auto component = world.schema().component("sound");
    const auto spot = world.schema().component("place");
    if (!component || !spot) throw std::logic_error("faltam os componentes de som");
    std::vector<EntityId> found;
    world.each(World::bit(*component), found);
    for (const EntityId id : found) {
      const std::string name(world.text(fieldIn<TextId>(world, id, "audio")));
      if (name.empty()) continue;
      const auto loaded = clip(name, false);
      if (!loaded) return std::unexpected(loaded.error());
      const auto channel = channelOf(world.text(fieldIn<TextId>(world, id, "channel")), name);
      if (!channel) return std::unexpected(channel.error());
      if (!*loaded) continue;
      Tone tone{.channel = *channel,
                .loudness = numberIn(world, id, "loudness"),
                .pitch = numberIn(world, id, "pitch"),
                .muffle = numberIn(world, id, "muffle"),
                .echo = numberIn(world, id, "echo")};
      const float earshot = numberIn(world, id, "earshot");
      if (earshot > 0 && world.has(id, *spot)) place(tone, ear, fieldIn<Vec3>(world, id, "at"), earshot);
      out.push_back({.id = (std::uint64_t{id.generation} << 32U) | id.slot,
                     .clip = *loaded,
                     .tone = tone,
                     .repeats = fieldIn<bool>(world, id, "repeats"),
                     .fade = numberIn(world, id, "fade"),
                     .bar = numberIn(world, id, "bar")});
    }
    return out;
  }

  ReadAsset read;
  std::map<std::string, std::shared_ptr<const Recording>> clips;
  std::map<std::string, std::future<Loaded>> coming;
  std::mutex ahead;                                               // guarda early
  std::map<std::string, std::shared_ptr<const Recording>> early;  // os adiantados que ninguém pediu ainda
  std::mutex busy;  // o dispositivo pede amostras em outra thread
  Mixer mixer;
  ma_device device;  // só vale se playing
  bool playing = false, paused = false;
};

Sound::Sound(ReadAsset read, bool device) : impl_(std::make_unique<Impl>(std::move(read))) {
  if (device) impl_->open();
}
Sound::Sound(Sound&&) noexcept = default;
Sound::~Sound() = default;

Result<void> Sound::follow(const World& world) {
  const Ear ear = earOf(world);
  auto held = impl_->held(world, ear);
  if (!held) return std::unexpected(std::move(held).error());
  std::vector<std::pair<std::shared_ptr<const Recording>, Tone>> cues;
  for (const Cue& cue : world.cues()) {
    const auto clip = impl_->clip(cue.audio, true);
    if (!clip) return std::unexpected(clip.error());
    const auto channel = channelOf(cue.channel, cue.audio);
    if (!channel) return std::unexpected(channel.error());
    Tone tone{.channel = *channel,
              .loudness = static_cast<float>(cue.loudness),
              .pitch = static_cast<float>(cue.pitch),
              .muffle = static_cast<float>(cue.muffle),
              .echo = static_cast<float>(cue.echo)};
    if (cue.at && cue.earshot > 0) place(tone, ear, *cue.at, static_cast<float>(cue.earshot));
    cues.emplace_back(*clip, tone);
  }
  const RoomSound room{.echo = static_cast<float>(stateField<double>(world, "roomEcho")),
                       .length = static_cast<float>(stateField<double>(world, "roomLength")),
                       .muffle = static_cast<float>(stateField<double>(world, "roomMuffle")),
                       .volume = volumeIn(world, "volume"),
                       .even = stateField<bool>(world, "evenSound"),
                       .channels = {volumeIn(world, "effectsVolume"), volumeIn(world, "musicVolume"),
                                    volumeIn(world, "voiceVolume")}};
  const std::scoped_lock lock(impl_->busy);
  impl_->mixer.room(room);
  impl_->mixer.hold(*std::move(held));
  for (auto& [clip, tone] : cues) impl_->mixer.cue(std::move(clip), tone);
  return {};
}

void Sound::prepare(const std::vector<std::string>& names) {
  // Os grandes já são preparados à parte quando alguém os pede, e soltos ocupariam muita memória.
  std::size_t left = std::size_t{1} << 23U;
  for (const std::string& name : names) {
    const auto bytes = impl_->read(name);
    if (!bytes || bytes->size() > large || bytes->size() > left) continue;
    left -= bytes->size();
    auto clip = decode(name, *bytes);
    if (!clip) continue;
    const std::scoped_lock lock(impl_->ahead);
    impl_->early.insert_or_assign(name, *std::move(clip));
  }
}

Result<void> Sound::lead(const World& world, std::span<const std::byte> file) {
  const auto loaded = decode("", {reinterpret_cast<const char*>(file.data()), file.size()});
  if (!loaded) return std::unexpected(loaded.error());
  const std::scoped_lock lock(impl_->busy);
  impl_->mixer.room({.volume = volumeIn(world, "volume"),
                     .even = stateField<bool>(world, "evenSound"),
                     .channels = {volumeIn(world, "effectsVolume"), volumeIn(world, "musicVolume"),
                                  volumeIn(world, "voiceVolume")}});
  impl_->mixer.cue(*loaded, {.channel = Channel::music});
  return {};
}

Result<void> Sound::renew(const std::string& name) {
  (void)impl_->takeEarly(name);
  const auto known = impl_->clips.find(name);
  if (known == impl_->clips.end()) return {};
  const auto bytes = impl_->read(name);
  if (!bytes) return std::unexpected(bytes.error());
  Loaded loaded = decode(name, *bytes);
  if (!loaded) return std::unexpected(std::move(loaded).error());
  known->second = *std::move(loaded);
  return {};
}

void Sound::pause(bool wanted) {
  const std::scoped_lock lock(impl_->busy);
  impl_->paused = wanted;
}

std::vector<float> Sound::next() {
  std::vector<float> out(std::size_t{soundRate / 60} * 2);
  impl_->mixer.render(out);
  return out;
}

}  // namespace adam
