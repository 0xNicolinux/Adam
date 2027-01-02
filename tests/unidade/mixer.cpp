#include "som/mixer.hpp"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <numbers>
#include <span>
#include <vector>

#include "som/sound_reader.hpp"

namespace {

using adam::Recording;
using adam::soundRate;

std::shared_ptr<const Recording> steady(std::int16_t value, std::size_t frames) {
  return std::make_shared<const Recording>(
      Recording{.samples = std::vector<std::int16_t>(frames * 2, value)});
}

std::shared_ptr<const Recording> wave(double hertz) {
  Recording clip;
  for (std::size_t i = 0; i < soundRate; ++i) {
    const double at = 2 * std::numbers::pi * hertz * static_cast<double>(i) / soundRate;
    const auto value = static_cast<std::int16_t>(std::lround(std::sin(at) * 16000));
    clip.samples.insert(clip.samples.end(), {value, value});
  }
  return std::make_shared<const Recording>(clip);
}

std::vector<float> heard(adam::Mixer& mixer, std::size_t frames) {
  std::vector<float> out(frames * 2);
  mixer.render(out);
  return out;
}

float loudest(std::span<const float> samples) {
  float out = 0;
  for (const float s : samples) out = std::max(out, std::abs(s));
  return out;
}

}  // namespace

TEST_CASE("um som solto sai como está no arquivo e acaba") {
  adam::Mixer mixer;
  const auto clip = wave(440);
  mixer.cue(clip, {});
  const auto out = heard(mixer, soundRate);
  double worst = 0;
  for (std::size_t i = 0; i < out.size(); ++i) {
    worst = std::max(worst, std::abs(out[i] - (static_cast<double>(clip->samples[i]) / 32768)));
  }
  CHECK(worst < 1e-4);
  CHECK(loudest(heard(mixer, 1000)) == 0);
}

TEST_CASE("o mesmo pedido em blocos diferentes dá as mesmas amostras") {
  adam::Mixer a;
  adam::Mixer b;
  for (adam::Mixer* mixer : {&a, &b}) {
    mixer->room({.echo = 0.4F});
    mixer->hold({{.id = 1, .clip = wave(300), .tone = {.pitch = 1.3F, .muffle = 0.5F}}});
  }
  const auto whole = heard(a, 6400);
  std::vector<float> parts;
  for (int i = 0; i < 10; ++i) {
    const auto part = heard(b, 640);
    parts.insert(parts.end(), part.begin(), part.end());
  }
  CHECK(whole == parts);
}

TEST_CASE("um som que dura entra e sai aos poucos, e não recomeça sozinho") {
  adam::Mixer mixer;
  const adam::Held once{.id = 7, .clip = steady(16384, 9600), .repeats = false, .fade = 0.05F};
  mixer.hold({once});
  const auto start = heard(mixer, 9600);
  CHECK(loudest(std::span(start).first(20)) < 0.05F);
  CHECK(start[9000] == doctest::Approx(0.5).epsilon(0.02));
  mixer.hold({once});  // continua pedido depois de acabar
  CHECK(loudest(heard(mixer, 9600)) == 0);

  adam::Held loop{.id = 8, .clip = steady(16384, 4800), .fade = 0.05F};
  mixer.hold({loop});
  (void)heard(mixer, 9600);
  mixer.hold({});
  const auto end = heard(mixer, 4800);
  CHECK(end[0] == doctest::Approx(0.5).epsilon(0.02));
  CHECK(loudest(std::span(end).last(100)) == 0);
}

TEST_CASE("a música troca na divisa do compasso") {
  adam::Mixer mixer;
  const adam::Held first{.id = 1, .clip = steady(8192, 4800), .fade = 0.004F, .bar = 0.5F};
  const adam::Held second{.id = 2, .clip = steady(-8192, 4800), .fade = 0.004F, .bar = 0.5F};
  mixer.hold({first});
  (void)heard(mixer, 10000);
  mixer.hold({second});  // no meio do compasso, que vai até 24000
  const auto out = heard(mixer, 20000);
  const auto at = [&](std::size_t frame) { return out[(frame - 10000) * 2]; };
  CHECK(at(23990) == doctest::Approx(0.25).epsilon(0.02));
  CHECK(at(24300) == doctest::Approx(-0.25).epsilon(0.02));
}

TEST_CASE("volumes, lados, abafamento e teto") {
  adam::Mixer mixer;
  mixer.cue(steady(16384, 48000), {.channel = adam::Channel::music, .left = 1, .right = 0});
  mixer.room({.channels = {1, 0.5F, 1}});
  auto out = heard(mixer, 4800);
  CHECK(out[9000] == doctest::Approx(0.25).epsilon(0.01));
  CHECK(out[9001] == 0);

  adam::Mixer dull;
  dull.cue(wave(8000), {.muffle = 1});
  CHECK(loudest(heard(dull, 4800)) < 0.02F);
  adam::Mixer deep;
  deep.cue(wave(60), {.muffle = 1});
  CHECK(loudest(heard(deep, 4800)) > 0.3F);

  adam::Mixer crowd;
  for (int i = 0; i < 12; ++i) crowd.cue(wave(200), {});
  CHECK(loudest(heard(crowd, 24000)) <= 0.88F);
}

TEST_CASE("de noite, o baixo e o alto chegam mais perto um do outro") {
  const auto after = [](float loudness, bool even) {
    adam::Mixer mixer;
    mixer.room({.even = even});
    mixer.cue(wave(200), {.loudness = loudness});
    heard(mixer, 40000);
    return loudest(heard(mixer, 4000));
  };
  CHECK(after(0.05F, true) > after(0.05F, false) * 1.5F);
  CHECK(after(1, true) < after(1, false) * 0.7F);
}

TEST_CASE("o eco some no tempo pedido") {
  adam::Mixer mixer;
  mixer.room({.length = 1});
  mixer.cue(steady(16384, 480), {.echo = 1});
  const auto out = heard(mixer, std::size_t{soundRate} * 2);
  const auto near = [&](double second) {
    const auto at = static_cast<std::size_t>(second * soundRate) * 2;
    return loudest(std::span(out).subspan(at, 9600));
  };
  CHECK(near(0.1) > 0.005F);
  CHECK(near(1.2) < near(0.1) * 0.01F);
}
