#include "render/noise.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "base/image.hpp"
#include "base/math.hpp"

namespace adam {
namespace {

using Point = std::array<float, 4>;

std::uint8_t byteOf(float value) {
  return static_cast<std::uint8_t>(std::clamp((value * 255) + 0.5F, 0.0F, 255.0F));
}

Image drawn(const std::vector<Point>& points, std::uint32_t side) {
  Image image{.extent = {.width = side, .height = side}, .rgba = {}};
  image.rgba.reserve(points.size() * 4);
  for (const Point& p : points) {
    const std::array<float, 4> kept{0.5F + (p[0] * 0.5F), 0.5F + (p[1] * 0.5F), 0.5F + (p[2] * 0.5F), p[3]};
    for (const float value : kept) image.rgba.push_back(byteOf(value));
  }
  return image;
}

std::vector<Point> halved(const std::vector<Point>& points, std::uint32_t side) {
  const std::size_t half = side / 2;
  std::vector<Point> out(half * half);
  for (std::size_t i = 0; i < points.size(); ++i) {
    Point& to = out[(i / side / 2 * half) + (i % side / 2)];
    for (std::size_t c = 0; c < to.size(); ++c) to.at(c) += points[i].at(c) / 4;
  }
  return out;
}

}  // namespace

Image noiseTable() {
  constexpr std::uint32_t side = 256;
  // SplitMix64, com início fixo: a tabela é a mesma em qualquer máquina.
  std::uint64_t seed = 3;
  std::vector<std::uint32_t> dice(std::size_t{side} * side);
  for (std::uint32_t& value : dice) {
    seed += 0x9e3779b97f4a7c15ULL;
    std::uint64_t mixed = (seed ^ (seed >> 30U)) * 0xbf58476d1ce4e5b9ULL;
    mixed = (mixed ^ (mixed >> 27U)) * 0x94d049bb133111ebULL;
    value = static_cast<std::uint32_t>(mixed >> 32U);
  }
  Image image{.extent = {.width = side, .height = side}, .rgba = {}};
  image.rgba.reserve(dice.size() * 4);
  for (std::uint32_t y = 0; y < side; ++y) {
    for (std::uint32_t x = 0; x < side; ++x) {
      const std::uint32_t here = dice[(std::size_t{y} * side) + x];
      // O deslocamento de uma fatia para a seguinte é o de bump, em shaders/noise.slang.
      const std::uint32_t next = dice[(std::size_t{(y + 119) % side} * side) + ((x + 37) % side)];
      for (const std::uint32_t value : {here, next, here >> 8U, here >> 16U}) {
        image.rgba.push_back(static_cast<std::uint8_t>(value & 0xffU));
      }
    }
  }
  return image;
}

std::vector<Image> rippleTable() {
  constexpr std::uint32_t side = 256;
  constexpr int waves = 72;
  constexpr float turn = 6.2831853F;
  std::vector<Point> points(std::size_t{side} * side);
  for (int w = 0; w < waves; ++w) {
    // Voltas inteiras para cada lado fecham a emenda. O passo do ângulo áureo espalha os rumos sem os
    // repetir.
    const float share = static_cast<float>(w) / waves;
    const float length = 2.5F + (22 * share * share);
    const float angle = static_cast<float>(w) * 2.399963F;
    const float a = std::round(length * static_cast<float>(cos(angle)));
    const float b = std::round(length * static_cast<float>(sin(angle)));
    const float size = std::max(std::hypot(a, b), 1.0F);
    const float phase = std::fmod(static_cast<float>(w) * 3.883F, turn);
    for (std::uint32_t i = 0; i < points.size(); ++i) {
      const auto x = static_cast<float>(i % side);
      const std::uint32_t row = i / side;
      const auto y = static_cast<float>(row);
      const float at = ((a * x + b * y) * turn / side) + phase;
      // Todas com a mesma inclinação: as curtas são baixas.
      const float slope = 0.052F * static_cast<float>(cos(at));
      points[i][0] += slope * a / size;
      points[i][1] += slope * b / size;
      points[i][2] += static_cast<float>(sin(at)) * 0.35F / size;
    }
  }
  for (Point& p : points) p[3] = (p[0] * p[0]) + (p[1] * p[1]);
  std::vector<Image> levels;
  for (std::uint32_t now = side; now > 0; now /= 2) {
    levels.push_back(drawn(points, now));
    if (now > 1) points = halved(points, now);
  }
  return levels;
}

}  // namespace adam
