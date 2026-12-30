#include "render/skylight.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <numbers>
#include <vector>

#include "base/hdr.hpp"
#include "base/image.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"
#include "gpu/gpu.hpp"
#include "gpu/types.hpp"

namespace adam {
namespace {

constexpr Extent whole{.width = 512, .height = 256};
constexpr float brightest = 24;          // o disco do sol passa de mil
constexpr std::size_t firstWide = 3;     // daqui em diante cada ponto olha a volta inteira
constexpr std::size_t surfaceLevel = 5;  // 16 por 8

struct Sheet {
  Extent extent;
  std::vector<Vec3> colors;
  [[nodiscard]] const Vec3& at(std::uint32_t x, std::uint32_t y) const {
    return colors[(std::size_t{y} * extent.width) + x];
  }
};

Vec3 capped(Vec3 c) { return {std::min(c.x, brightest), std::min(c.y, brightest), std::min(c.z, brightest)}; }

// A média do que cabe em cada ponto da imagem nova.
Sheet reduced(const Light& photo, Extent to) {
  Sheet out{.extent = to, .colors = {}};
  out.colors.reserve(std::size_t{to.width} * to.height);
  const Extent from = photo.extent;
  for (std::uint32_t y = 0; y < to.height; ++y) {
    const std::uint32_t top = y * from.height / to.height;
    const std::uint32_t bottom = std::max((y + 1) * from.height / to.height, top + 1);
    for (std::uint32_t x = 0; x < to.width; ++x) {
      const std::uint32_t left = x * from.width / to.width;
      const std::uint32_t right = std::max((x + 1) * from.width / to.width, left + 1);
      Vec3 sum;
      for (std::uint32_t v = top; v < bottom; ++v) {
        for (std::uint32_t u = left; u < right; ++u) {
          const std::size_t i = ((std::size_t{v} * from.width) + u) * 3;
          sum = sum + capped({photo.rgb[i], photo.rgb[i + 1], photo.rgb[i + 2]});
        }
      }
      out.colors.push_back(sum * (1 / static_cast<float>((bottom - top) * (right - left))));
    }
  }
  return out;
}

Sheet halved(const Sheet& sheet) {
  Light copy{.extent = sheet.extent, .rgb = {}};
  copy.rgb.reserve(sheet.colors.size() * 3);
  for (const Vec3& color : sheet.colors) copy.rgb.insert(copy.rgb.end(), {color.x, color.y, color.z});
  return reduced(
      copy, {.width = std::max(sheet.extent.width / 2, 1U), .height = std::max(sheet.extent.height / 2, 1U)});
}

// Para onde olha cada ponto da imagem, com -z no meio.
Vec3 wayOf(Extent extent, std::uint32_t x, std::uint32_t y) {
  constexpr float pi = std::numbers::pi_v<float>;
  const float down = (static_cast<float>(y) + 0.5F) / static_cast<float>(extent.height) * pi;
  const float around = (((static_cast<float>(x) + 0.5F) / static_cast<float>(extent.width)) - 0.5F) * 2 * pi;
  return {std::sin(around) * std::sin(down), std::cos(down), -std::cos(around) * std::sin(down)};
}

// A média do céu em volta de cada direção. sharp é o quanto a mancha é estreita: o expoente do cosseno.
Sheet spread(const Sheet& from, Extent to, float sharp) {
  std::vector<Vec3> ways;
  std::vector<float> areas;
  for (std::uint32_t y = 0; y < from.extent.height; ++y) {
    for (std::uint32_t x = 0; x < from.extent.width; ++x) {
      const Vec3 way = wayOf(from.extent, x, y);
      ways.push_back(way);
      areas.push_back(std::sqrt(std::max(1 - (way.y * way.y), 0.0F)));
    }
  }
  Sheet out{.extent = to, .colors = {}};
  for (std::uint32_t y = 0; y < to.height; ++y) {
    for (std::uint32_t x = 0; x < to.width; ++x) {
      const Vec3 way = wayOf(to, x, y);
      Vec3 sum;
      float weights = 0;
      for (std::size_t i = 0; i < ways.size(); ++i) {
        const float facing = dot(way, ways[i]);
        if (facing <= 0) continue;
        const float weight = areas[i] * (sharp == 1 ? facing : std::exp((facing - 1) * sharp));
        sum = sum + from.colors[i] * weight;
        weights += weight;
      }
      out.colors.push_back(sum * (1 / std::max(weights, 1e-6F)));
    }
  }
  return out;
}

// Um número em 16 bits. A luz vai de 0 a brightest: sem sinal, infinito nem números minúsculos.
std::uint16_t half(float value) {
  const auto bits = std::bit_cast<std::uint32_t>(std::max(value, 0.0F));
  if (bits < 0x38800000U) return 0;
  return static_cast<std::uint16_t>((bits - 0x38000000U) >> 13U);
}

}  // namespace

PackedImage skyLevels(const Light& photo) {
  PackedImage out{.format = Format::hdr, .extent = whole, .bytes = {}};
  const auto put = [&out](const Sheet& sheet) {
    for (const Vec3& color : sheet.colors) {
      const std::array<std::uint16_t, 4> texel = {half(color.x), half(color.y), half(color.z), half(1)};
      const std::size_t at = out.bytes.size();
      out.bytes.resize(at + sizeof(texel));
      std::memcpy(&out.bytes[at], texel.data(), sizeof(texel));
    }
  };
  Sheet level = reduced(photo, whole);
  const Sheet small = reduced(photo, {.width = 128, .height = 64});
  const Sheet smaller = reduced(photo, {.width = 64, .height = 32});
  for (std::size_t i = 0;; ++i) {
    put(level);
    const Extent next{.width = std::max(level.extent.width / 2, 1U),
                      .height = std::max(level.extent.height / 2, 1U)};
    if (next == level.extent) return out;
    if (i + 1 < firstWide || i + 1 > surfaceLevel) {
      level = halved(level);
    } else if (i + 1 == surfaceLevel) {
      level = spread(smaller, next, 1);
    } else {
      // A mancha tem a largura de um ponto desta imagem.
      const float point = 2 * std::numbers::pi_v<float> / static_cast<float>(next.width);
      level = spread(next.width > 32 ? small : smaller, next, 1 / (point * point));
    }
  }
}

}  // namespace adam
