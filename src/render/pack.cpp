#include "render/pack.hpp"

#include <bc7enc.h>
#include <rgbcx.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <future>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "base/image.hpp"
#include "gpu/gpu.hpp"
#include "gpu/types.hpp"
#include "render/shrink.hpp"

namespace adam {
namespace {

constexpr std::size_t smallest = std::size_t{256} * 256;
constexpr std::size_t fewColors = 256;

using Block = std::array<std::uint8_t, 64>;  // 4 por 4 pontos

// Um bloco que passa da borda repete o último ponto.
Block blockAt(const Image& image, std::uint32_t x, std::uint32_t y) {
  Block out{};
  for (std::uint32_t i = 0; i < 16; ++i) {
    const std::size_t column = std::min(x + (i % 4), image.extent.width - 1);
    const std::size_t row = std::min(y + (i / 4), image.extent.height - 1);
    std::memcpy(&out.at(std::size_t{i} * 4), &image.rgba[((row * image.extent.width) + column) * 4], 4);
  }
  return out;
}

bool isPixelArt(const Image& image) {
  std::set<std::uint32_t> colors;
  for (std::size_t i = 0; i < image.rgba.size(); i += 4) {
    std::uint32_t color = 0;
    std::memcpy(&color, &image.rgba[i], sizeof(color));
    colors.insert(color);
    if (colors.size() > fewColors) return false;
  }
  return true;
}

Format formatFor(Meaning meaning) {
  switch (meaning) {
    case Meaning::relief:
      return Format::packedRelief;
    case Meaning::finish:
      return Format::packedFinish;
    case Meaning::color:
    case Meaning::around:
      break;
  }
  return Format::packedColor;
}

bc7enc_compress_block_params colorOptions() {
  bc7enc_compress_block_params options;
  bc7enc_compress_block_params_init(&options);
  // Os três canais valem o mesmo: a imagem ainda vai ser iluminada.
  bc7enc_compress_block_params_init_linear_weights(&options);
  options.m_max_partitions = 16;
  return options;
}

void packRows(const Image& image, std::uint32_t first, std::uint32_t last, Meaning meaning,
              const bc7enc_compress_block_params& options, std::uint8_t* to) {
  for (std::uint32_t y = first; y < std::min(last, image.extent.height); y += 4) {
    for (std::uint32_t x = 0; x < image.extent.width; x += 4) {
      const Block block = blockAt(image, x, y);
      if (meaning == Meaning::color) {
        bc7enc_compress_block(to, block.data(), &options);
      } else {
        // Do relevo valem os dois primeiros canais; do acabamento, o segundo e o terceiro.
        const std::uint32_t channel = meaning == Meaning::relief ? 0 : 1;
        rgbcx::encode_bc5_hq(to, block.data(), channel, channel + 1, 4, 3);
      }
      to += packedBlock;
    }
  }
}

}  // namespace

std::optional<PackedImage> pack(const std::vector<Image>& levels, Meaning meaning) {
  const Image& whole = levels.front();
  if (whole.rgba.size() / 4 < smallest || isPixelArt(whole)) return std::nullopt;
  // As tabelas dos dois compressores, uma vez só.
  static const bool ready = [] {
    bc7enc_compress_block_init();
    rgbcx::init();
    return true;
  }();
  if (!ready) return std::nullopt;
  const bc7enc_compress_block_params options = colorOptions();
  PackedImage out{.format = formatFor(meaning), .extent = whole.extent, .bytes = {}};
  out.bytes.resize(packedBytes(whole.extent));
  // Uma imagem grande leva um segundo em um núcleo só: cada um faz uma faixa dela.
  constexpr std::uint32_t strip = 256;
  std::vector<std::future<void>> strips;
  std::size_t at = 0;
  for (const Image& level : levels) {
    const std::size_t row = std::size_t{(level.extent.width + 3) / 4} * packedBlock;
    for (std::uint32_t y = 0; y < level.extent.height; y += strip) {
      strips.push_back(std::async(y == 0 ? std::launch::deferred : std::launch::async,
                                  [&level, &options, &out, meaning, from = at + (y / 4 * row), y] {
                                    packRows(level, y, y + strip, meaning, options, &out.bytes[from]);
                                  }));
    }
    at += std::size_t{(level.extent.height + 3) / 4} * row;
  }
  for (std::future<void>& one : strips) one.get();
  return out;
}

bool isWhole(const Image& image) {
  for (std::size_t i = 3; i < image.rgba.size(); i += 4) {
    if (image.rgba[i] < 230) return false;
  }
  return true;
}

bool isWhole(const PackedImage& image) {
  if (image.format != Format::packedColor) return false;
  const std::size_t blocks =
      std::size_t{(image.extent.width + 3) / 4} * ((image.extent.height + 3) / 4);  // os da imagem inteira
  for (std::size_t i = 0; i < blocks; ++i) {
    std::uint64_t low = 0;
    std::memcpy(&low, &image.bytes[i * packedBlock], sizeof(low));
    // O modo do BC7 é o primeiro bit ligado. Do 0 ao 3 não há alfa; no 6, as duas pontas dele têm 7 bits, a
    // partir do 49. O compressor não usa o 4 nem o 5, e o 7 só serve a quem tem alfa.
    const int mode = std::countr_zero(low & 0xFFU);
    if (mode <= 3) continue;
    if (mode != 6) return false;
    if (((low >> 49U) & 127U) < 115 || ((low >> 56U) & 127U) < 115) return false;
  }
  return true;
}

std::string written(const PackedImage& image) {
  const std::array<std::uint32_t, 3> head = {static_cast<std::uint32_t>(image.format), image.extent.width,
                                             image.extent.height};
  std::string out(sizeof(head) + image.bytes.size(), '\0');
  std::memcpy(out.data(), head.data(), sizeof(head));
  std::memcpy(&out[sizeof(head)], image.bytes.data(), image.bytes.size());
  return out;
}

std::optional<PackedImage> readPacked(const std::string& bytes) {
  std::array<std::uint32_t, 3> head{};
  if (bytes.size() <= sizeof(head)) return std::nullopt;
  std::memcpy(head.data(), bytes.data(), sizeof(head));
  PackedImage out{
      .format = Format::packedColor, .extent = {.width = head[1], .height = head[2]}, .bytes = {}};
  constexpr std::uint32_t largest = 16384;
  if (out.extent.width == 0 || out.extent.height == 0 || std::max(head[1], head[2]) > largest)
    return std::nullopt;
  bool known = false;
  for (const Format format : {Format::packedColor, Format::packedRelief, Format::packedFinish}) {
    if (head[0] != static_cast<std::uint32_t>(format)) continue;
    out.format = format;
    known = true;
  }
  if (!known || bytes.size() - sizeof(head) != packedBytes(out.extent)) return std::nullopt;
  out.bytes.resize(bytes.size() - sizeof(head));
  std::memcpy(out.bytes.data(), &bytes[sizeof(head)], out.bytes.size());
  return out;
}

}  // namespace adam
