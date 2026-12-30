#include "base/hdr.hpp"

#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "base/error.hpp"
#include "base/image.hpp"

namespace adam {
namespace {

constexpr std::uint32_t largest = 8192;

// O que ainda falta ler do arquivo.
struct Rest {
  std::span<const std::byte> bytes;

  std::optional<std::uint8_t> next() {
    if (bytes.empty()) return std::nullopt;
    const auto out = std::to_integer<std::uint8_t>(bytes.front());
    bytes = bytes.subspan(1);
    return out;
  }
  std::optional<std::string_view> line() {
    for (std::size_t i = 0; i < bytes.size(); ++i) {
      if (bytes[i] != std::byte{'\n'}) continue;
      // Um byte lido como letra é o que string_view promete.
      const std::string_view out(reinterpret_cast<const char*>(bytes.data()),
                                 i);  // NOLINT(*-reinterpret-cast)
      bytes = bytes.subspan(i + 1);
      return out;
    }
    return std::nullopt;
  }
};

// "-Y 512 +X 1024": a única ordem que os programas gravam.
std::optional<Extent> sizeIn(std::string_view text) {
  const auto number = [&text](std::string_view before) -> std::uint32_t {
    if (!text.starts_with(before)) return 0;
    text.remove_prefix(before.size());
    std::uint32_t out = 0;
    const auto read = std::from_chars(text.data(), text.data() + text.size(), out);
    text.remove_prefix(static_cast<std::size_t>(read.ptr - text.data()));
    return out;
  };
  Extent out;
  out.height = number("-Y ");
  out.width = number(" +X ");
  if (out.width == 0 || out.height == 0 || out.width > largest || out.height > largest) return std::nullopt;
  return out;
}

using Row = std::vector<std::uint8_t>;  // quatro por ponto

// Cada canal da fileira em pedaços: repetidos ou soltos.
bool readPacked(Rest& rest, std::size_t width, Row& row) {
  for (std::size_t channel = 0; channel < 4; ++channel) {
    for (std::size_t x = 0; x < width;) {
      const auto count = rest.next();
      if (!count) return false;
      const bool same = *count > 128;
      const std::size_t length = same ? *count - 128U : *count;
      if (length == 0 || x + length > width) return false;
      auto value = same ? rest.next() : std::optional<std::uint8_t>(0);
      for (std::size_t i = 0; i < length; ++i, ++x) {
        if (!same) value = rest.next();
        if (!value) return false;
        row[(x * 4) + channel] = *value;
      }
    }
  }
  return true;
}

bool readRow(Rest& rest, std::size_t width, Row& row) {
  const std::array<std::byte, 4> mark = {std::byte{2}, std::byte{2}, static_cast<std::byte>(width >> 8U),
                                         static_cast<std::byte>(width & 0xffU)};
  if (width >= 8 && width < 32768 && rest.bytes.size() >= 4 && rest.bytes[0] == mark[0] &&
      rest.bytes[1] == mark[1] && rest.bytes[2] == mark[2] && rest.bytes[3] == mark[3]) {
    rest.bytes = rest.bytes.subspan(4);
    return readPacked(rest, width, row);
  }
  for (std::uint8_t& value : row) {
    const auto read = rest.next();
    if (!read) return false;
    value = *read;
  }
  return true;
}

}  // namespace

Result<Light> readHdr(std::span<const std::byte> file) {
  Rest rest{file};
  const auto first = rest.line();
  if (!first || !first->starts_with("#?")) return std::unexpected(Error{"não é uma imagem .hdr (Radiance)"});
  for (auto line = rest.line(); line && !line->empty(); line = rest.line()) {
    if (line->starts_with("FORMAT=") && *line != "FORMAT=32-bit_rle_rgbe")
      return std::unexpected(Error{"este .hdr não está em 32-bit_rle_rgbe"});
  }
  const auto size = rest.line();
  const auto extent = size ? sizeIn(*size) : std::nullopt;
  if (!extent) return std::unexpected(Error{"este .hdr não diz o tamanho, ou passa de 8192 pontos de lado"});
  Light out{.extent = *extent, .rgb = {}};
  out.rgb.reserve(std::size_t{extent->width} * extent->height * 3);
  Row row(std::size_t{extent->width} * 4);
  for (std::uint32_t y = 0; y < extent->height; ++y) {
    if (!readRow(rest, extent->width, row)) return std::unexpected(Error{"este .hdr está pela metade"});
    for (std::size_t i = 0; i < row.size(); i += 4) {
      const float scale = row[i + 3] == 0 ? 0 : std::ldexp(1.0F, row[i + 3] - 136);
      for (std::size_t c = 0; c < 3; ++c) out.rgb.push_back(static_cast<float>(row[i + c]) * scale);
    }
  }
  return out;
}

}  // namespace adam
