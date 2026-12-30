#include "render/clusters.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

#include "estado/schema.hpp"
#include "estado/space.hpp"
#include "render/frame_data.hpp"
#include "render/matrix.hpp"

namespace adam {
namespace {

// Os pedaços da vista que guardam uma lista de esferas. Iguais em shaders/light.slang.
constexpr std::uint32_t across = 16;
constexpr std::uint32_t upward = 9;
constexpr std::uint32_t inward = 24;
constexpr float firstSlice = 0.5F;
constexpr float slicesPerDouble = 2.4F;

// Mais perto que isto, a esfera pode estar em volta da câmera.
constexpr float closest = 0.05F;

struct Range {
  std::uint32_t first = 0, last = 0;
};

// Os pedaços, de 0 a count, que o trecho de low a high da tela toca.
Range cells(float low, float high, std::uint32_t count) {
  const auto cell = [count](float value) {
    const float at = (value * 0.5F + 0.5F) * static_cast<float>(count);
    return static_cast<std::uint32_t>(std::clamp(at, 0.0F, static_cast<float>(count - 1)));
  };
  return {.first = cell(low), .last = cell(high)};
}

std::uint32_t slice(float ahead) {
  const float at = std::log2(std::max(ahead, firstSlice) / firstSlice) * slicesPerDouble;
  return static_cast<std::uint32_t>(std::min(at, static_cast<float>(inward - 1)));
}

}  // namespace

std::vector<std::uint32_t> clustersOf(const Matrix& clip, bool deep, std::span<const Ball> balls) {
  const std::size_t words = (balls.size() + 31) / 32;
  std::vector<std::uint32_t> out(std::size_t{across} * upward * inward * words, 0);
  for (std::size_t l = 0; l < balls.size(); ++l) {
    const Ball& ball = balls[l];
    const auto line = [&](std::size_t row) {
      const Vec3 along{clip[row][0], clip[row][1], clip[row][2]};
      return std::pair(dot(along, ball.at) + clip[row][3], length(along) * ball.radius);
    };
    const float ahead = deep ? line(3).first : 1;
    const float nearest = deep ? ahead - ball.radius : 1;
    const float farthest = deep ? ahead + ball.radius : 1;
    const auto range = [&](std::size_t row, std::uint32_t count) -> Range {
      if (nearest <= closest) return {.first = 0, .last = count - 1};
      const auto [middle, reach] = line(row);
      const float low = middle - reach;
      const float high = middle + reach;
      return cells(low / (low < 0 ? nearest : farthest), high / (high > 0 ? nearest : farthest), count);
    };
    const Range x = range(0, across);
    const Range y = range(1, upward);
    const Range z = deep ? Range{.first = slice(nearest), .last = slice(farthest)} : Range{};
    for (std::uint32_t k = z.first; k <= z.last; ++k) {
      for (std::uint32_t j = y.first; j <= y.last; ++j) {
        for (std::uint32_t i = x.first; i <= x.last; ++i) {
          const std::size_t cell = (((std::size_t{k} * upward) + j) * across) + i;
          out[(cell * words) + (l / 32)] |= 1U << (l % 32);
        }
      }
    }
  }
  return out;
}

}  // namespace adam
