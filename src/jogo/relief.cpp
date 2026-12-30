#include "jogo/relief.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "base/error.hpp"
#include "base/image.hpp"
#include "base/png.hpp"
#include "estado/model.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"
#include "estado/terrain.hpp"

namespace adam {
namespace {

constexpr std::uint32_t maxSide = 1024;
constexpr std::string_view digits = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
constexpr int base = static_cast<int>(digits.size());

// Um número de 0 a 3843 em duas letras.
void put(std::string& out, int value) {
  out += digits[static_cast<std::size_t>(value / base)];
  out += digits[static_cast<std::size_t>(value % base)];
}
std::optional<int> take(std::string_view& text) {
  if (text.size() < 2) return std::nullopt;
  const std::size_t high = digits.find(text[0]);
  const std::size_t low = digits.find(text[1]);
  if (high == std::string_view::npos || low == std::string_view::npos) return std::nullopt;
  text.remove_prefix(2);
  return (static_cast<int>(high) * base) + static_cast<int>(low);
}
constexpr int runMark = (base * base) - 1;  // depois dele vem quantos pontos seguidos não mudaram

}  // namespace

void Dents::add(int x, int z, float metres) {
  std::int16_t& step = steps_[place(x, z)];
  step = static_cast<std::int16_t>(
      std::clamp(static_cast<int>(step) + static_cast<int>(std::lround(metres / unit)), -most, most - 200));
}

std::string Dents::text() const {
  std::string out;
  int still = 0;
  const auto flush = [&] {
    while (still > 0) {
      const int run = std::min(still, runMark);
      put(out, runMark);
      put(out, run);
      still -= run;
    }
  };
  for (const std::int16_t step : steps_) {
    if (step == 0) {
      ++still;
      continue;
    }
    flush();
    put(out, step + most);
  }
  return out;
}

bool Dents::read(std::string_view text) {
  std::ranges::fill(steps_, std::int16_t{0});
  std::size_t next = 0;
  while (!text.empty()) {
    const auto value = take(text);
    if (!value) return false;
    if (*value == runMark) {
      const auto run = take(text);
      if (!run) return false;
      next += static_cast<std::size_t>(*run);
      continue;
    }
    if (next >= steps_.size()) return false;
    steps_[next++] = static_cast<std::int16_t>(*value - most);
  }
  return next <= steps_.size();
}

Result<Relief> Relief::read(const Terrain& terrain, const std::string& file) {
  auto heights = readHeights(std::as_bytes(std::span(file)));
  if (!heights) return std::unexpected(Error{std::move(heights).error().message, terrain.heights});
  const Extent whole = heights->extent;
  if (whole.width < 2 || whole.height < 2)
    return std::unexpected(
        Error{"a imagem das alturas precisa de dois pontos de cada lado", terrain.heights});
  const TerrainCut cut =
      terrain.cut.value_or(TerrainCut{.columns = whole.width - 1, .rows = whole.height - 1});
  if (cut.columns == 0 || cut.rows == 0 || cut.column + cut.columns >= whole.width ||
      cut.row + cut.rows >= whole.height) {
    return std::unexpected(Error{std::format("o corte sai da imagem: ela tem {} por {} quadrados",
                                             whole.width - 1, whole.height - 1)});
  }
  if (cut.columns > maxSide || cut.rows > maxSide) {
    return std::unexpected(
        Error{std::format("um terreno tem até {0} por {0} quadrados; divida a imagem com cut", maxSide)});
  }
  return Relief(terrain, *std::move(heights), cut);
}

Vertex Relief::vertex(std::uint32_t column, std::uint32_t row, int x, int z, const Dents* dents) const {
  const std::int64_t left = static_cast<std::int64_t>(cut_.column) + column + x;
  const std::int64_t top = static_cast<std::int64_t>(cut_.row) + row + z;
  // Os vizinhos vêm da imagem inteira: dois cortes têm a mesma luz na emenda.
  const auto tall = [&](int dx, int dz) {
    return at(left + dx, top + dz) + (dents == nullptr ? 0.0F : dents->at(x + dx, z + dz));
  };
  const Vec3 normal = normalized(
      Vec3{(tall(-1, 0) - tall(1, 0)) / (2 * stepX_), 1, (tall(0, -1) - tall(0, 1)) / (2 * stepZ_)});
  return {.at = {static_cast<float>(static_cast<int>(column) + x) * stepX_, tall(0, 0),
                 static_cast<float>(static_cast<int>(row) + z) * stepZ_},
          .u = static_cast<float>(left) / static_cast<float>(heights_.extent.width - 1),
          .normal = normal,
          .v = static_cast<float>(top) / static_cast<float>(heights_.extent.height - 1)};
}

}  // namespace adam
