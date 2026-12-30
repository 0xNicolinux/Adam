#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "estado/block_map.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"

namespace adam {

enum class Facing : std::uint8_t { right, left, up, down, near, far };
constexpr std::array<Facing, 6> facings = {Facing::right, Facing::left, Facing::up,
                                           Facing::down,  Facing::near, Facing::far};

// Para onde uma face olha, e o que é direita e alto para quem a olha de frente.
struct FaceAxes {
  Vec3 out, right, up;
};
constexpr FaceAxes axesOf(Facing facing) {
  switch (facing) {
    case Facing::right:
      return {.out = {1, 0, 0}, .right = {0, 0, -1}, .up = {0, 1, 0}};
    case Facing::left:
      return {.out = {-1, 0, 0}, .right = {0, 0, 1}, .up = {0, 1, 0}};
    case Facing::up:
      return {.out = {0, 1, 0}, .right = {1, 0, 0}, .up = {0, 0, -1}};
    case Facing::down:
      return {.out = {0, -1, 0}, .right = {1, 0, 0}, .up = {0, 0, 1}};
    case Facing::near:
      return {.out = {0, 0, 1}, .right = {1, 0, 0}, .up = {0, 1, 0}};
    case Facing::far:
      break;
  }
  return {.out = {0, 0, -1}, .right = {-1, 0, 0}, .up = {0, 1, 0}};
}

// Uma casa do mapa: a coluna, a altura e a distância, nos eixos x, y e z da cena.
struct Cell {
  int x = 0, y = 0, z = 0;
};

// Um pedaço do mapa, com side casas de lado. along vai para cima, ou para perto se ele é visto de cima.
struct BlockChunk {
  static constexpr int side = 16;
  int x = 0, along = 0;
};

// O mapa em casas de três eixos, seja ele visto de lado ou de cima.
class BlockGrid {
 public:
  explicit BlockGrid(const BlockMap& map) : map_(map) {
    for (const auto& layer : map.layers) {
      rows_ = std::max(rows_, static_cast<int>(layer.size()));
      for (const auto& line : layer) columns_ = std::max(columns_, static_cast<int>(line.size()));
    }
  }

  [[nodiscard]] Cell size() const {
    const int layers = static_cast<int>(map_.layers.size());
    return map_.floor ? Cell{columns_, layers, rows_} : Cell{columns_, rows_, layers};
  }
  // Zero fora do mapa ou onde não há bloco.
  [[nodiscard]] char letter(Cell cell) const {
    if (!map_.grown.empty()) {
      if (const auto known = map_.grown.find({cell.x, cell.y, cell.z}); known != map_.grown.end())
        return map_.blocks.contains(known->second) ? known->second : '\0';
    }
    const auto layer = static_cast<std::size_t>(map_.floor ? cell.y : -1 - cell.z);
    if (cell.x < 0 || layer >= map_.layers.size()) return 0;
    const auto& lines = map_.layers[layer];
    const auto row =
        static_cast<std::size_t>(map_.floor ? cell.z : static_cast<int>(lines.size()) - 1 - cell.y);
    if (row >= lines.size() || static_cast<std::size_t>(cell.x) >= lines[row].size()) return 0;
    const char found = lines[row][static_cast<std::size_t>(cell.x)];
    return map_.blocks.contains(found) ? found : '\0';
  }
  [[nodiscard]] bool isGrown(Cell cell) const { return map_.grown.contains({cell.x, cell.y, cell.z}); }
  [[nodiscard]] const Block* block(Cell cell) const {
    const char found = letter(cell);
    return found == 0 ? nullptr : &map_.blocks.at(found);
  }
  [[nodiscard]] static Cell beside(Cell cell, Facing facing) {
    const Vec3 out = axesOf(facing).out;
    return {cell.x + static_cast<int>(out.x), cell.y + static_cast<int>(out.y),
            cell.z + static_cast<int>(out.z)};
  }

  // Todas as casas com bloco, em ordem.
  template <class Visit>
  void each(Visit visit) const {
    eachIn({}, size(), visit);
  }
  // Só um pedaço delas, com todas as camadas.
  template <class Visit>
  void eachIn(BlockChunk chunk, Visit visit) const {
    if (!map_.grown.empty()) {
      eachGrown(chunk, visit);
      return;
    }
    const Cell whole = size();
    const int x = chunk.x * BlockChunk::side;
    const int along = chunk.along * BlockChunk::side;
    Cell end{std::min(x + BlockChunk::side, whole.x), whole.y, whole.z};
    int& last = map_.floor ? end.z : end.y;
    last = std::min(along + BlockChunk::side, last);
    eachIn(map_.floor ? Cell{x, 0, along} : Cell{x, along, 0}, end, visit);
  }
  [[nodiscard]] BlockChunk chunks() const {
    const auto count = [](int cells) { return (cells + BlockChunk::side - 1) / BlockChunk::side; };
    return {.x = count(columns_), .along = count(rows_)};
  }

  // Meias medidas de uma casa, e o meio dela na cena.
  [[nodiscard]] Vec3 half() const {
    const float thick = (map_.depth > 0 ? map_.depth : map_.size) / 2;
    return map_.floor ? Vec3{map_.size / 2, thick, map_.size / 2} : Vec3{map_.size / 2, map_.size / 2, thick};
  }
  [[nodiscard]] Vec3 center(Cell cell) const {
    const Vec3 h = half();
    const float x = (static_cast<float>(cell.x) * 2 + 1) * h.x;
    const float y = (static_cast<float>(cell.y) * 2 + 1) * h.y;
    if (map_.floor) return {x, y, (static_cast<float>(cell.z) * 2 + 1) * h.z};
    return {x, y, static_cast<float>(cell.z + 1) * (map_.depth > 0 ? map_.depth : 0.02F)};
  }

 private:
  // Um pedaço que pode estar fora do arquivo, e ter mais camadas que ele.
  template <class Visit>
  void eachGrown(BlockChunk chunk, Visit& visit) const {
    int layers = static_cast<int>(map_.layers.size());
    for (const auto& [cell, letter] : map_.grown)
      layers = std::max(layers, map_.floor ? cell[1] + 1 : -cell[2]);
    const int x = chunk.x * BlockChunk::side;
    const int along = chunk.along * BlockChunk::side;
    const int side = BlockChunk::side;
    eachIn(map_.floor ? Cell{x, 0, along} : Cell{x, along, 0},
           map_.floor ? Cell{x + side, layers, along + side} : Cell{x + side, along + side, layers}, visit);
  }

  template <class Visit>
  void eachIn(Cell first, Cell end, Visit& visit) const {
    for (int z = first.z; z < end.z; ++z) {
      for (int y = first.y; y < end.y; ++y) {
        for (int x = first.x; x < end.x; ++x) {
          const Cell cell{x, y, map_.floor ? z : -1 - z};
          if (const Block* const found = block(cell)) visit(cell, *found);
        }
      }
    }
  }

  const BlockMap& map_;
  int columns_ = 0, rows_ = 0;
};

// Para que lado uma rampa sobe, se o bloco for uma.
[[nodiscard]] constexpr std::optional<Facing> risesTo(BlockShape shape) {
  switch (shape) {
    case BlockShape::rampRight:
      return Facing::right;
    case BlockShape::rampLeft:
      return Facing::left;
    case BlockShape::rampFar:
      return Facing::far;
    case BlockShape::rampNear:
      return Facing::near;
    default:
      return std::nullopt;
  }
}
[[nodiscard]] constexpr bool isSolid(BlockShape shape) {
  return shape == BlockShape::block || risesTo(shape).has_value();
}
// O bloco tapa por inteiro o lado dele que olha para cá.
[[nodiscard]] constexpr bool covers(const Block* block, Facing side) {
  if (block == nullptr) return false;
  if (block->shape == BlockShape::block) return true;
  const auto rises = risesTo(block->shape);
  return rises && (side == *rises || side == Facing::down);
}
[[nodiscard]] constexpr Facing opposite(Facing facing) {
  return static_cast<Facing>(static_cast<unsigned>(facing) ^ 1U);
}

}  // namespace adam
