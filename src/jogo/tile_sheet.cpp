#include "jogo/tile_sheet.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <iterator>
#include <span>
#include <string>
#include <utility>

#include "base/error.hpp"
#include "base/image.hpp"
#include "base/png.hpp"
#include "estado/block_map.hpp"

namespace adam {

Result<void> TileSheet::arrange() {
  std::size_t next = 0;
  for (auto& [tile, place] : places_) place = next++;
  const std::size_t count = std::max<std::size_t>(next, 1);
  // Mais ou menos quadrada, qualquer que seja a forma dos quadrados.
  const double shape = static_cast<double>(height_ + (2 * rim_)) / (width_ + (2 * rim_));
  columns_ = static_cast<std::uint32_t>(
      std::clamp(std::ceil(std::sqrt(static_cast<double>(count) * shape)), 1.0, static_cast<double>(count)));
  rows_ = static_cast<std::uint32_t>((count + columns_ - 1) / columns_);
  if (std::max(whole().width, whole().height) <= maxImageSide) return {};
  return std::unexpected(
      Error{std::format("os {} quadrados usados não cabem em uma imagem de {} pontos", next, maxImageSide)});
}

Result<std::string> TileSheet::cut(const std::string& png, const std::string& name) const {
  const auto from = readPng(std::as_bytes(std::span(png)));
  if (!from) return std::unexpected(Error{from.error().message, name});
  Image out{.extent = whole(), .rgba = {}};
  out.rgba.resize(static_cast<std::size_t>(out.extent.width) * out.extent.height * 4);
  for (const auto& [tile, place] : places_) {
    if (tile.column >= from->extent.width / width_ || tile.row >= from->extent.height / height_) {
      return std::unexpected(
          Error{std::format("não há um quadrado na coluna {}, linha {}: a imagem tem {} por {}", tile.column,
                            tile.row, from->extent.width / width_, from->extent.height / height_),
                name});
    }
    copy(*from, tile, place, out);
  }
  const auto file = writePng(out);
  if (!file) return std::unexpected(file.error());
  std::string bytes;
  bytes.reserve(file->size());
  std::ranges::transform(*file, std::back_inserter(bytes), [](std::byte b) { return static_cast<char>(b); });
  return bytes;
}

std::pair<float, float> TileSheet::spot(BlockTile tile, float u, float v) const {
  const auto [x, y] = corner(places_.at(tile));
  return {
      (static_cast<float>(x + rim_) + (u * static_cast<float>(width_))) / static_cast<float>(whole().width),
      (static_cast<float>(y + rim_) + (v * static_cast<float>(height_))) /
          static_cast<float>(whole().height)};
}

std::pair<std::uint32_t, std::uint32_t> TileSheet::corner(std::size_t place) const {
  const auto at = static_cast<std::uint32_t>(place);
  return {at % columns_ * (width_ + (2 * rim_)), at / columns_ * (height_ + (2 * rim_))};
}

void TileSheet::copy(const Image& from, BlockTile tile, std::size_t place, Image& to) const {
  const auto [left, top] = corner(place);
  const auto inside = [&](std::uint32_t at, std::uint32_t side) {
    return std::clamp(at, rim_, rim_ + side - 1) - rim_;
  };
  for (std::uint32_t y = 0; y < height_ + (2 * rim_); ++y) {
    for (std::uint32_t x = 0; x < width_ + (2 * rim_); ++x) {
      const std::size_t source =
          (((static_cast<std::size_t>(tile.row) * height_) + inside(y, height_)) * from.extent.width) +
          (static_cast<std::size_t>(tile.column) * width_) + inside(x, width_);
      const std::size_t target = (static_cast<std::size_t>(top + y) * to.extent.width) + left + x;
      std::copy_n(from.rgba.begin() + static_cast<std::ptrdiff_t>(source * 4), 4,
                  to.rgba.begin() + static_cast<std::ptrdiff_t>(target * 4));
    }
  }
}

}  // namespace adam
