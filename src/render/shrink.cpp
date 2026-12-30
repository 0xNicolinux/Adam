#include "render/shrink.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include "base/image.hpp"

namespace adam {
namespace {

using Texel = std::array<float, 4>;

// Uma imagem em luz de verdade: na curva da tela, a média de preto e branco sairia escura demais.
struct Sheet {
  Extent extent;
  std::vector<Texel> texels;
  [[nodiscard]] const Texel& at(std::uint32_t x, std::uint32_t y) const {
    return texels[(std::size_t{y} * extent.width) + x];
  }
};

float toLight(float c) { return c <= 0.04045F ? c / 12.92F : std::pow((c + 0.055F) / 1.055F, 2.4F); }
float toScreen(float c) { return c <= 0.0031308F ? c * 12.92F : (1.055F * std::pow(c, 1 / 2.4F)) - 0.055F; }

Sheet read(const Image& image, Meaning meaning) {
  std::array<float, 256> curve{};
  for (std::size_t i = 0; i < curve.size(); ++i) {
    const float value = static_cast<float>(i) / 255;
    curve.at(i) = meaning == Meaning::color ? toLight(value) : value;
  }
  Sheet sheet{.extent = image.extent, .texels = std::vector<Texel>(image.rgba.size() / 4)};
  for (std::size_t i = 0; i < sheet.texels.size(); ++i) {
    const std::uint8_t* const from = &image.rgba[i * 4];
    sheet.texels[i] = {curve.at(from[0]), curve.at(from[1]), curve.at(from[2]),
                       static_cast<float>(from[3]) / 255};
  }
  return sheet;
}

Image write(const Sheet& sheet, Meaning meaning) {
  Image image{.extent = sheet.extent, .rgba = {}};
  image.rgba.reserve(sheet.texels.size() * 4);
  for (const Texel& texel : sheet.texels) {
    for (std::size_t i = 0; i < 4; ++i) {
      const float value = i < 3 && meaning == Meaning::color ? toScreen(texel.at(i)) : texel.at(i);
      image.rgba.push_back(static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0F, 1.0F) * 255)));
    }
  }
  return image;
}

// Os pontos de origem que cabem em um de destino, e o peso de cada um. Em tamanho ímpar são três.
struct Span {
  std::uint32_t first = 0, count = 0;
  std::array<float, 3> weights{};
};
Span cover(std::uint32_t at, std::uint32_t from, std::uint32_t to) {
  const float low = static_cast<float>(at) * static_cast<float>(from) / static_cast<float>(to);
  const float high = static_cast<float>(at + 1) * static_cast<float>(from) / static_cast<float>(to);
  Span span{.first = static_cast<std::uint32_t>(low)};
  for (std::uint32_t i = 0; i < span.weights.size() && span.first + i < from; ++i) {
    const auto start = static_cast<float>(span.first + i);
    const float weight = std::min(high, start + 1) - std::max(low, start);
    if (weight <= 1e-4F) break;
    span.weights.at(span.count++) = weight;
  }
  return span;
}

// O que é transparente não dá cor à média.
Sheet half(const Sheet& sheet) {
  Sheet out{.extent = {std::max(sheet.extent.width / 2, 1U), std::max(sheet.extent.height / 2, 1U)},
            .texels = {}};
  out.texels.reserve(std::size_t{out.extent.width} * out.extent.height);
  for (std::uint32_t y = 0; y < out.extent.height; ++y) {
    const Span rows = cover(y, sheet.extent.height, out.extent.height);
    for (std::uint32_t x = 0; x < out.extent.width; ++x) {
      const Span columns = cover(x, sheet.extent.width, out.extent.width);
      Texel sum{};
      float all = 0;
      for (std::uint32_t j = 0; j < rows.count; ++j) {
        for (std::uint32_t i = 0; i < columns.count; ++i) {
          const Texel& from = sheet.at(columns.first + i, rows.first + j);
          const float weight = columns.weights.at(i) * rows.weights.at(j);
          for (std::size_t c = 0; c < 3; ++c) sum.at(c) += from.at(c) * from[3] * weight;
          sum[3] += from[3] * weight;
          all += weight;
        }
      }
      for (std::size_t c = 0; c < 3 && sum[3] > 0; ++c) sum.at(c) /= sum[3];
      sum[3] /= all;
      out.texels.push_back(sum);
    }
  }
  return out;
}

constexpr float cutout = 0.5F;  // igual ao de shaders/scene.slang

float seen(const Sheet& sheet, float scale) {
  const auto count =
      std::ranges::count_if(sheet.texels, [scale](const Texel& t) { return t[3] * scale >= cutout; });
  return static_cast<float>(count) / static_cast<float>(sheet.texels.size());
}

// Folhas e grades finas sumiriam ao longe: aumenta a opacidade até aparecer a mesma parte que de perto.
void keepSeen(Sheet& sheet, float wanted) {
  float low = 0.25F;
  float high = 4;
  for (int i = 0; i < 12; ++i) {
    const float middle = (low + high) / 2;
    (seen(sheet, middle) < wanted ? low : high) = middle;
  }
  for (Texel& texel : sheet.texels) texel[3] = std::min(texel[3] * high, 1.0F);
}

// Os pontos transparentes recebem a cor dos vizinhos: na borda, a leitura lisa mistura os dois.
void fillHidden(std::vector<Sheet>& sheets) {
  for (std::size_t i = sheets.size() - 1; i-- > 0;) {
    const Sheet& small = sheets[i + 1];
    Sheet& sheet = sheets[i];
    for (std::uint32_t y = 0; y < sheet.extent.height; ++y) {
      for (std::uint32_t x = 0; x < sheet.extent.width; ++x) {
        Texel& texel = sheet.texels[(std::size_t{y} * sheet.extent.width) + x];
        if (texel[3] > 0) continue;
        const Texel& from =
            small.at(std::min(x / 2, small.extent.width - 1), std::min(y / 2, small.extent.height - 1));
        std::copy_n(from.begin(), 3, texel.begin());
      }
    }
  }
}

}  // namespace

std::vector<Image> shrink(Image image, Meaning meaning, Holes holes) {
  std::vector<Sheet> sheets = {read(image, meaning)};
  while (sheets.back().extent != Extent{1, 1}) sheets.push_back(half(sheets.back()));
  const bool clear = std::ranges::any_of(sheets.front().texels, [](const Texel& t) { return t[3] < 1; });
  if (clear) {
    fillHidden(sheets);
  }
  if (clear && holes == Holes::grown) {
    const float wanted = seen(sheets.front(), 1);
    for (std::size_t i = 1; i < sheets.size(); ++i) keepSeen(sheets[i], wanted);
  }
  std::vector<Image> out;
  // Sem partes transparentes a original não muda nem no último bit.
  out.push_back(clear ? write(sheets.front(), meaning) : std::move(image));
  for (std::size_t i = 1; i < sheets.size(); ++i) out.push_back(write(sheets[i], meaning));
  return out;
}

}  // namespace adam
