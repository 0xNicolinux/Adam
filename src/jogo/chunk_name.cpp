#include "jogo/chunk_name.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "estado/block_map.hpp"
#include "jogo/block_grid.hpp"

namespace adam {
namespace {

constexpr std::string_view digits = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
constexpr std::size_t editSize = 5;  // coluna, linha, camada e a letra, em dois

std::optional<int> takeNumber(std::string_view& text) {
  int out = 0;
  const auto read = std::from_chars(text.data(), text.data() + text.size(), out);
  if (read.ec != std::errc() || out < -100'000 || out > 100'000) return std::nullopt;
  text.remove_prefix(static_cast<std::size_t>(read.ptr - text.data()));
  return out;
}
bool skip(std::string_view& text, char mark) {
  if (!text.starts_with(mark)) return false;
  text.remove_prefix(1);
  return true;
}

}  // namespace

std::string ChunkName::text() const {
  return isSheet ? file + "@" : std::format("{}@{},{}{}{}", file, x, along, edits.empty() ? "" : ":", edits);
}

std::optional<ChunkName> readChunkName(std::string_view name) {
  const std::size_t mark = name.rfind(".luau@");
  if (mark == std::string_view::npos) return std::nullopt;
  const std::size_t end = mark + std::string_view(".luau").size();
  ChunkName out{.file = std::string(name.substr(0, end)), .edits = {}};
  std::string_view rest = name.substr(end + 1);
  out.isSheet = rest.empty();
  if (out.isSheet) return out;
  const auto x = takeNumber(rest);
  if (!x || !skip(rest, ',')) return std::nullopt;
  const auto along = takeNumber(rest);
  if (!along || (!rest.empty() && !skip(rest, ':'))) return std::nullopt;
  out.x = *x;
  out.along = *along;
  out.edits = rest;
  return out;
}

std::string writeEdits(const std::vector<BlockEdit>& edits, BlockChunk chunk, bool floor) {
  std::string out;
  for (const BlockEdit& edit : edits) {
    const int along = floor ? edit.cell.z : edit.cell.y;
    const int layer = floor ? edit.cell.y : -1 - edit.cell.z;
    const auto letter = static_cast<unsigned char>(edit.letter);
    for (const int digit : {edit.cell.x - (chunk.x * BlockChunk::side) + 1,
                            along - (chunk.along * BlockChunk::side) + 1, layer, letter / 16, letter % 16})
      out += digits[static_cast<std::size_t>(digit)];
  }
  return out;
}

std::optional<std::vector<BlockEdit>> readEdits(std::string_view text, BlockChunk chunk, bool floor) {
  if (text.size() % editSize != 0) return std::nullopt;
  std::vector<BlockEdit> out;
  for (; !text.empty(); text.remove_prefix(editSize)) {
    std::array<int, editSize> digit{};
    for (std::size_t i = 0; i < editSize; ++i) {
      const std::size_t found = digits.find(text[i]);
      if (found == std::string_view::npos) return std::nullopt;
      digit.at(i) = static_cast<int>(found);
    }
    const auto [x, along, layer, high, low] = digit;
    const int column = (chunk.x * BlockChunk::side) + x - 1;
    const int line = (chunk.along * BlockChunk::side) + along - 1;
    out.push_back({.cell = floor ? Cell{column, layer, line} : Cell{column, line, -1 - layer},
                   .letter = static_cast<char>((high * 16) + low)});
  }
  return out;
}

char* letterAt(BlockMap& map, Cell cell) {
  const int layer = map.floor ? cell.y : -1 - cell.z;
  if (layer < 0 || static_cast<std::size_t>(layer) >= map.layers.size()) return nullptr;
  auto& lines = map.layers[static_cast<std::size_t>(layer)];
  const int row = map.floor ? cell.z : static_cast<int>(lines.size()) - 1 - cell.y;
  if (row < 0 || static_cast<std::size_t>(row) >= lines.size()) return nullptr;
  std::string& line = lines[static_cast<std::size_t>(row)];
  if (cell.x < 0 || static_cast<std::size_t>(cell.x) >= line.size()) return nullptr;
  return &line[static_cast<std::size_t>(cell.x)];
}

void complete(BlockMap& map) {
  std::size_t rows = 0;
  std::size_t columns = 0;
  for (const auto& layer : map.layers) {
    rows = std::max(rows, layer.size());
    for (const std::string& line : layer) columns = std::max(columns, line.size());
  }
  for (auto& layer : map.layers) {
    // De lado, as camadas se alinham por baixo; de cima, pelo fundo.
    layer.insert(map.floor ? layer.end() : layer.begin(), rows - layer.size(), "");
    for (std::string& line : layer) line.resize(columns, '.');
  }
}

}  // namespace adam
