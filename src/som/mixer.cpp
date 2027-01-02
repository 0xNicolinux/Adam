#include "som/mixer.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <numbers>
#include <span>
#include <utility>
#include <vector>

#include "som/sound_reader.hpp"

namespace adam {
namespace {

constexpr std::size_t blockFrames = 64;
constexpr float ceiling = 0.87F;
constexpr auto rate = static_cast<float>(soundRate);

struct Pair {
  float left = 0, right = 0;
};

Pair sampleAt(const Recording& clip, std::int64_t frame, bool repeats) {
  const auto count = static_cast<std::int64_t>(clip.frames());
  if (repeats) {
    frame = ((frame % count) + count) % count;
  } else if (frame < 0 || frame >= count) {
    return {};
  }
  const auto at = static_cast<std::size_t>(frame) * 2;
  return {.left = static_cast<float>(clip.samples[at]) / 32768,
          .right = static_cast<float>(clip.samples[at + 1]) / 32768};
}

float curve(float a, float b, float c, float d, float t) {
  return b + (0.5F * t * (c - a + (t * ((2 * a) - (5 * b) + (4 * c) - d + (t * ((3 * (b - c)) + d - a))))));
}

// Entre duas amostras, uma curva por quatro delas. Em um lugar inteiro, é a própria amostra.
Pair between(const Recording& clip, double at, bool repeats) {
  const auto whole = static_cast<std::int64_t>(std::floor(at));
  const auto t = static_cast<float>(at - static_cast<double>(whole));
  const Pair b = sampleAt(clip, whole, repeats);
  if (t == 0) return b;
  const Pair a = sampleAt(clip, whole - 1, repeats);
  const Pair c = sampleAt(clip, whole + 1, repeats);
  const Pair d = sampleAt(clip, whole + 2, repeats);
  return {.left = curve(a.left, b.left, c.left, d.left, t),
          .right = curve(a.right, b.right, c.right, d.right, t)};
}

// De 0, nada, a 1, só o grave: quanto o filtro acompanha cada amostra.
float follows(float muffle) {
  const float cut = 20000 * std::pow(0.011F, std::clamp(muffle, 0.0F, 1.0F));
  return 1 - std::exp(-2 * std::numbers::pi_v<float> * cut / rate);
}

}  // namespace

void Mixer::hold(std::vector<Held> wanted) {
  for (Voice& voice : voices_) {
    if (voice.id == 0) continue;
    const auto found = std::ranges::find(wanted, voice.id, &Held::id);
    const bool kept = found != wanted.end() && found->clip == voice.clip;
    if (kept && !(voice.leaving && voice.bar == 0)) {
      update(voice, *found);
      wanted.erase(found);
    } else if (!voice.leaving) {
      voice.leaving = true;
      voice.changed = voice.bar > 0;  // a saída também espera o compasso
      if (voice.waiting) voice.over = true;
    }
  }
  const bool playing = std::ranges::any_of(voices_, [](const Voice& v) { return v.bar > 0 && !v.over; });
  if (!playing) origin_ = now_;
  for (Held& held : wanted) {
    Voice voice{.id = held.id, .clip = held.clip, .tone = held.tone, .next = held.tone};
    voice.repeats = held.repeats;
    voice.fade = held.fade;
    voice.bar = std::max(held.bar, 0.0F);
    voice.waiting = voice.bar > 0;
    voices_.push_back(std::move(voice));
  }
}

void Mixer::update(Voice& voice, Held& wanted) {
  voice.leaving = false;
  voice.fade = wanted.fade;
  voice.repeats = wanted.repeats;
  voice.next = wanted.tone;
  voice.changed = voice.bar > 0 && wanted.tone.loudness != voice.tone.loudness;
  if (voice.changed) return;
  voice.tone = wanted.tone;
}

void Mixer::cue(std::shared_ptr<const Recording> clip, const Tone& tone) {
  Voice voice{.clip = std::move(clip), .tone = tone, .next = tone};
  voice.level = 1;
  voices_.push_back(std::move(voice));
}

std::uint64_t Mixer::untilBar(const Voice& voice) const {
  const auto bar = static_cast<std::uint64_t>(std::max(std::llround(voice.bar * rate), 1LL));
  const std::uint64_t past = (now_ - origin_) % bar;
  return past == 0 ? 0 : bar - past;
}

void Mixer::turnBar(Voice& voice) {
  voice.waiting = false;
  voice.changed = false;
  voice.tone = voice.next;
}

void Mixer::render(std::span<float> out) {
  while (!out.empty()) {
    std::size_t frames = std::min(out.size() / 2, blockFrames);
    // Um bloco para na divisa do compasso, para a música trocar na amostra certa.
    for (Voice& voice : voices_) {
      if (!voice.waiting && !voice.changed) continue;
      const std::uint64_t left = untilBar(voice);
      if (left == 0) {
        turnBar(voice);
      } else {
        frames = std::min<std::size_t>(frames, left);
      }
    }
    block(out.first(frames * 2));
    out = out.subspan(frames * 2);
    now_ += frames;
  }
}

float Mixer::evened(std::span<const float> out) const {
  float wanted = 1;
  if (room_.even) {
    float sum = 0;
    for (const float sample : out) sum += sample * sample;
    const float level = std::sqrt(sum / static_cast<float>(out.size()));
    wanted = std::clamp(std::pow(std::max(level, 0.001F) / 0.1F, -0.6F), 0.2F, 2.2F);
  }
  // Abaixa em 5 ms, para um estrondo não escapar, e sobe em um terço de segundo.
  const float next = evened_ + ((wanted - evened_) * (wanted < evened_ ? 0.25F : 0.004F));
  return !room_.even && std::abs(next - 1) < 0.0005F ? 1 : next;
}

void Mixer::block(std::span<float> out) {
  std::array<float, blockFrames * 2> buffer{};
  const std::span<float> sent = std::span(buffer).first(out.size());
  std::ranges::fill(out, 0.0F);
  for (Voice& voice : voices_) {
    if (!voice.waiting && !voice.over) add(voice, out, sent);
  }
  // Um que acabou, mas ainda é pedido, fica na lista calado: se saísse, começaria de novo.
  std::erase_if(voices_, [](const Voice& voice) { return voice.over && (voice.id == 0 || voice.leaving); });
  echo_.length(room_.length);
  for (std::size_t i = 0; i < out.size(); i += 2) echo_.run(sent[i], sent[i + 1], out[i], out[i + 1]);
  const float before = std::exchange(evened_, evened(out));
  for (std::size_t i = 0; i < out.size(); i += 2) {
    const float even = std::lerp(before, evened_, static_cast<float>(i + 2) / static_cast<float>(out.size()));
    out[i] *= even;
    out[i + 1] *= even;
    // Segura o que passaria do teto: aperta na hora e solta em um quinto de segundo. Ele fica 1 dB abaixo do
    // fim da escala, porque entre duas amostras a onda sobe um pouco mais do que elas.
    const float peak = std::max(std::abs(out[i]), std::abs(out[i + 1])) * room_.volume;
    const float over = peak > ceiling ? 1 - (ceiling / peak) : 0;
    pressed_ = over > pressed_ ? over : pressed_ + ((over - pressed_) / (rate * 0.2F));
    const float gain = room_.volume * (1 - pressed_);
    out[i] *= gain;
    out[i + 1] *= gain;
  }
}

void Mixer::add(Voice& voice, std::span<float> out, std::span<float> sent) {
  const Tone& tone = voice.tone;
  const bool music = tone.channel == Channel::music;
  const float loud =
      std::max(tone.loudness, 0.0F) * room_.channels.at(static_cast<std::size_t>(tone.channel));
  const float muffle = 1 - ((1 - tone.muffle) * (1 - (music ? 0 : room_.muffle)));
  const float follow = follows(muffle);
  const std::array<float, 3> goal = {
      loud * tone.left, loud * tone.right,
      loud * std::clamp(tone.echo + (music ? 0 : room_.echo), 0.0F, 1.0F) * std::max(tone.left, tone.right)};
  if (std::exchange(voice.fresh, false)) voice.gain = goal;
  // Quem acompanha o volume pedido leva o tempo de fade; nunca salta, para não estalar.
  const float glide = 1 - std::exp(-3 / (std::max(voice.fade, 0.01F) * rate));
  const float ramp = 1 / (std::max(voice.fade, 0.004F) * rate);
  const double step = std::clamp(static_cast<double>(tone.pitch), 0.05, 8.0);
  const auto end = static_cast<double>(voice.clip->frames());
  const bool leaving = voice.leaving && !voice.changed;
  for (std::size_t i = 0; i < out.size(); i += 2) {
    for (std::size_t g = 0; g < 3; ++g) voice.gain.at(g) += (goal.at(g) - voice.gain.at(g)) * glide;
    voice.level = std::clamp(voice.level + (leaving ? -ramp : ramp), 0.0F, 1.0F);
    Pair now = between(*voice.clip, voice.at, voice.repeats);
    if (tone.narrow) now.left = now.right = (now.left + now.right) / 2;
    if (muffle > 0.001F) {
      auto& [a, b, c, d] = voice.dull;
      a += (now.left - a) * follow;
      b += (a - b) * follow;
      c += (now.right - c) * follow;
      d += (c - d) * follow;
      now = {.left = b, .right = d};
    }
    // A curva da entrada mantém a força constante quando uma música sai e outra entra.
    const float level = std::sin(voice.level * std::numbers::pi_v<float> / 2);
    out[i] += now.left * voice.gain[0] * level;
    out[i + 1] += now.right * voice.gain[1] * level;
    sent[i] += now.left * voice.gain[2] * level;
    sent[i + 1] += now.right * voice.gain[2] * level;
    voice.at += step;
    if (voice.at >= end) {
      if (!voice.repeats) voice.over = true;
      voice.at = std::fmod(voice.at, end);
    }
    if (voice.over) return;
    if (leaving && voice.level <= 0) {
      voice.over = true;
      return;
    }
  }
}

}  // namespace adam
