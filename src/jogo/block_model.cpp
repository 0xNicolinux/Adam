#include "jogo/block_model.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "base/error.hpp"
#include "estado/block_map.hpp"
#include "estado/model.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"
#include "jogo/block_grid.hpp"
#include "jogo/tile_sheet.hpp"

namespace adam {
namespace {

// Um canto de uma face, e onde ele cai no quadrado da imagem.
struct Corner {
  Vec3 at;
  float u = 0, v = 0;
};

Vec3 times(Vec3 a, Vec3 b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }

std::vector<Corner> square(Vec3 center, Vec3 half, Facing facing) {
  const FaceAxes axes = axesOf(facing);
  std::vector<Corner> out;
  out.reserve(4);
  for (const auto [u, v] : {std::pair{0.0F, 1.0F}, {1.0F, 1.0F}, {1.0F, 0.0F}, {0.0F, 0.0F}}) {
    const Vec3 at = axes.out + axes.right * (2 * u - 1) + axes.up * (1 - 2 * v);
    out.push_back({.at = center + times(at, half), .u = u, .v = v});
  }
  return out;
}

// Os cantos de um lado do bloco. Em uma rampa, o de cima se inclina, os dos lados perdem um canto e o de onde
// ela começa não existe.
std::vector<Corner> cornersOf(Vec3 center, Vec3 half, BlockShape shape, Facing facing) {
  const auto rises = risesTo(shape);
  if (rises && facing == opposite(*rises)) return {};
  std::vector<Corner> out = square(center, half, facing);
  if (!rises || facing == *rises || facing == Facing::down) return out;
  const Vec3 toward = axesOf(*rises).out;
  const auto isCut = [&](const Corner& corner) {
    return dot(corner.at - center, toward) < 0 && corner.at.y > center.y;
  };
  if (facing == Facing::up) {
    for (Corner& corner : out) {
      if (isCut(corner)) corner.at.y = center.y - half.y;
    }
  } else {
    std::erase_if(out, isCut);
  }
  return out;
}

// O vizinho encosta neste lado e o esconde.
bool isHidden(const BlockGrid& grid, Cell cell, const Block& block, Facing facing) {
  const Block* const other = grid.block(BlockGrid::beside(cell, facing));
  const auto rises = risesTo(block.shape);
  if (rises && facing == Facing::up) return false;
  if (covers(other, opposite(facing))) return true;
  if (other == nullptr || other->shape != block.shape) return false;
  if (block.shape == BlockShape::ledge) return true;
  // Duas rampas iguais, lado a lado.
  return rises && facing != Facing::down && facing != *rises && facing != opposite(*rises);
}

// Um bloco se junta aos iguais e a quem encosta nele por inteiro. A borda do mapa também conta, menos a de
// cima em um mapa de lado: a fase continua no pedaço seguinte.
bool joinsTo(const BlockGrid& grid, Cell cell, Facing side, bool sideView) {
  const Cell other = BlockGrid::beside(cell, side);
  const Cell whole = grid.size();
  const int along = sideView ? other.y : other.z;
  if (grid.isGrown(cell) || grid.isGrown(other))
    return grid.letter(other) == grid.letter(cell) || covers(grid.block(other), opposite(side));
  if (other.x < 0 || other.x >= whole.x || along < 0) return true;
  if (!sideView && along >= whole.z) return true;
  return grid.letter(other) == grid.letter(cell) || covers(grid.block(other), opposite(side));
}

// O quadrado da imagem que uma face mostra, já com a emenda com os vizinhos.
BlockTile tileOf(const BlockMap& map, const BlockGrid& grid, Cell cell, const Block& block, Facing facing) {
  const bool front = facing == Facing::near || (facing == Facing::far && !map.floor);
  BlockTile tile = facing == Facing::up ? block.top : front ? block.tile : block.side;
  if (!block.joins || facing != (map.floor ? Facing::up : Facing::near)) return tile;
  const Facing above = map.floor ? Facing::far : Facing::up;
  std::uint32_t joined = 0;
  std::uint32_t bit = 1;
  for (const Facing side : {above, Facing::right, opposite(above), Facing::left}) {
    if (joinsTo(grid, cell, side, !map.floor)) joined |= bit;
    bit *= 2;
  }
  tile.column += joined % 4;
  tile.row += joined / 4;
  return tile;
}

struct Face {
  Cell cell;
  BlockTile tile;
  std::vector<Corner> corners;
};

std::vector<Face> facesOf(const BlockMap& map, std::optional<BlockChunk> chunk) {
  const BlockGrid grid(map);
  std::vector<Face> out;
  const auto visit = [&](Cell cell, const Block& block) {
    if (map.depth == 0 || block.shape == BlockShape::none) {
      Vec3 half = grid.half();
      half.z = 0;
      const Facing seen = Facing::near;
      BlockTile tile = tileOf(map, grid, cell, block, seen);
      out.push_back({.cell = cell, .tile = tile, .corners = square(grid.center(cell), half, seen)});
      return;
    }
    for (const Facing facing : facings) {
      if (isHidden(grid, cell, block, facing)) continue;
      auto corners = cornersOf(grid.center(cell), grid.half(), block.shape, facing);
      if (corners.empty()) continue;
      out.push_back(
          {.cell = cell, .tile = tileOf(map, grid, cell, block, facing), .corners = std::move(corners)});
    }
  };
  if (chunk) {
    grid.eachIn(*chunk, visit);
  } else {
    grid.each(visit);
  }
  return out;
}

// Triângulos em leque a partir do primeiro canto.
void addFan(std::vector<std::uint32_t>& indices, std::span<const std::uint32_t> corners) {
  for (std::size_t i = 2; i < corners.size(); ++i) {
    for (const std::size_t at : {std::size_t{0}, i - 1, i}) indices.push_back(corners[at]);
  }
}

void addFace(ModelPart& part, const Face& face, const TileSheet& sheet) {
  const auto& c = face.corners;
  const Vec3 normal = normalized(cross(c[1].at - c[0].at, c[2].at - c[0].at));
  std::array<std::uint32_t, 4> order{};
  for (std::size_t i = 0; i < c.size(); ++i) {
    order.at(i) = static_cast<std::uint32_t>(part.vertices.size());
    const auto [u, v] = sheet.spot(face.tile, c[i].u, c[i].v);
    part.vertices.push_back({.at = c[i].at, .u = u, .normal = normal, .v = v});
  }
  addFan(part.indices, std::span(order).first(c.size()));
}

// As imagens do mapa, só com os quadrados de sheet.
Result<std::vector<std::string>> cutImages(const BlockMap& map, const BlockImages& images,
                                           const TileSheet& sheet) {
  std::vector<std::string> out;
  for (const auto& [png, name] : {std::pair{&images.image, &map.image}, {&images.relief, &map.relief}}) {
    if (png->empty()) continue;
    auto cut = sheet.cut(*png, *name);
    if (!cut) return std::unexpected(std::move(cut).error());
    out.push_back(*std::move(cut));
  }
  return out;
}

Result<TileSheet> wholeSheet(const BlockMap& map) {
  TileSheet sheet(map.cell, map.cell);
  for (const auto& [letter, block] : map.blocks) {
    sheet.use(block.top);
    sheet.use(block.side);
    for (std::uint32_t i = 0; i < (block.joins ? 16U : 1U); ++i) {
      const BlockTile& first = map.floor && block.joins ? block.top : block.tile;
      sheet.use({.column = first.column + (i % 4), .row = first.row + (i / 4)});
    }
    sheet.use(block.tile);
  }
  if (auto done = sheet.arrange(); !done) return std::unexpected(std::move(done).error());
  return sheet;
}

}  // namespace

Result<ModelFile> sheetOf(const BlockMap& map, const BlockImages& images) {
  const auto sheet = wholeSheet(map);
  if (!sheet) return std::unexpected(sheet.error());
  auto cut = cutImages(map, images, *sheet);
  if (!cut) return std::unexpected(std::move(cut).error());
  ModelFile out;
  out.images = *std::move(cut);
  return out;
}

Result<ModelFile> chunkOf(const BlockMap& map, BlockChunk chunk) {
  const auto sheet = wholeSheet(map);
  if (!sheet) return std::unexpected(sheet.error());
  ModelPart part;
  for (const Face& face : facesOf(map, chunk)) addFace(part, face, *sheet);
  ModelFile out;
  if (part.indices.empty()) return out;
  part.image = 0;
  if (!map.relief.empty()) part.relief = 1;
  out.parts.push_back(std::move(part));
  return out;
}

Result<ModelFile> modelOf(const BlockMap& map, const BlockImages& images) {
  const std::vector<Face> faces = facesOf(map, std::nullopt);
  TileSheet sheet(map.cell, map.cell);
  for (const Face& face : faces) sheet.use(face.tile);
  if (auto done = sheet.arrange(); !done) return std::unexpected(std::move(done).error());
  ModelFile out;
  auto cut = cutImages(map, images, sheet);
  if (!cut) return std::unexpected(std::move(cut).error());
  out.images = *std::move(cut);
  std::map<std::pair<int, int>, ModelPart> chunks;
  for (const Face& face : faces) {
    const int along = map.floor ? face.cell.z : face.cell.y;
    addFace(chunks[{along / BlockChunk::side, face.cell.x / BlockChunk::side}], face, sheet);
  }
  out.parts.reserve(chunks.size());
  for (auto& [place, part] : chunks) {
    part.image = 0;
    if (out.images.size() > 1) part.relief = 1;
    out.parts.push_back(std::move(part));
  }
  return out;
}

namespace {

Solid solidIn(const BlockMap& map, bool ledges, std::optional<BlockChunk> chunk) {
  const BlockGrid grid(map);
  const Vec3 half = grid.half();
  Solid out;
  // Os quadrados dividem os cantos: sem isso, um corpo tropeçaria na emenda entre dois blocos.
  std::map<std::array<long, 3>, std::uint32_t> known;
  const auto indexOf = [&](Vec3 at) {
    const std::array<long, 3> key = {std::lround(at.x / half.x), std::lround(at.y / half.y),
                                     std::lround(at.z / half.z)};
    const auto [found, isNew] = known.emplace(key, static_cast<std::uint32_t>(out.points.size()));
    if (isNew) out.points.push_back(at);
    return found->second;
  };
  const auto visit = [&](Cell cell, const Block& block) {
    if (map.depth == 0 && cell.z != -1) return;  // figuras planas: só a primeira camada segura
    if (ledges ? block.shape != BlockShape::ledge : !isSolid(block.shape)) return;
    for (const Facing facing : facings) {
      if (ledges ? facing != Facing::up : isHidden(grid, cell, block, facing)) continue;
      const auto corners = cornersOf(grid.center(cell), half, block.shape, facing);
      std::array<std::uint32_t, 4> order{};
      for (std::size_t i = 0; i < corners.size(); ++i) order.at(i) = indexOf(corners[i].at);
      addFan(out.indices, std::span(order).first(corners.size()));
    }
  };
  if (chunk) {
    grid.eachIn(*chunk, visit);
  } else {
    grid.each(visit);
  }
  return out;
}

}  // namespace

Solid solidOf(const BlockMap& map, bool ledges) { return solidIn(map, ledges, std::nullopt); }
Solid solidOf(const BlockMap& map, bool ledges, BlockChunk chunk) { return solidIn(map, ledges, chunk); }

}  // namespace adam
