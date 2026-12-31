#include "jogo/terrain_model.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include "estado/model.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"
#include "estado/terrain.hpp"
#include "jogo/bores.hpp"
#include "jogo/relief.hpp"

namespace adam {
namespace {

// O pedaço que começa em um quadrado do corte. A diagonal é a mesma que a física usa.
ModelPart partAt(const Relief& relief, const GroundPatch& patch, const Dents* dents = nullptr) {
  const auto [column, row, across, along] = patch;
  ModelPart part;
  part.vertices.reserve(static_cast<std::size_t>(across + 1) * (along + 1));
  part.indices.reserve(static_cast<std::size_t>(across) * along * 6);
  for (std::uint32_t z = 0; z <= along; ++z) {
    for (std::uint32_t x = 0; x <= across; ++x)
      part.vertices.push_back(relief.vertex(column, row, static_cast<int>(x), static_cast<int>(z), dents));
  }
  const std::uint32_t line = across + 1;
  for (std::uint32_t z = 0; z < along; ++z) {
    for (std::uint32_t x = 0; x < across; ++x) {
      const std::uint32_t at = (z * line) + x;
      for (const std::uint32_t i : {at, at + line, at + line + 1, at, at + line + 1, at + 1})
        part.indices.push_back(i);
    }
  }
  return part;
}

GroundPatch patchAt(const Relief& relief, std::uint32_t column, std::uint32_t row) {
  return {.column = column,
          .row = row,
          .across = std::min(relief.side(), relief.cut().columns - column),
          .along = std::min(relief.side(), relief.cut().rows - row)};
}

bool isBored(const Relief& relief, const GroundPatch& patch, const std::vector<Bore>& bores) {
  return std::ranges::any_of(bores, [&](const Bore& bore) { return reaches(bore, relief, patch); });
}

// Junta os triângulos de um pedaço aos de um corpo.
void addTo(Solid& solid, const ModelPart& part, Vec3 corner) {
  const auto first = static_cast<std::uint32_t>(solid.points.size());
  for (const Vertex& vertex : part.vertices) solid.points.push_back(vertex.at - corner);
  for (const std::uint32_t index : part.indices) solid.indices.push_back(first + index);
}

// Os túneis do arquivo e os que as regras furaram.
std::vector<Bore> allBores(const Relief& relief, const GroundEdits& edits) {
  std::vector<Bore> out = relief.caves();
  out.insert(out.end(), edits.bores.begin(), edits.bores.end());
  return out;
}

}  // namespace

ModelFile modelOf(const Relief& relief) {
  const TerrainCut& cut = relief.cut();
  const std::uint32_t side = relief.side();
  // Uma faixa estreita não se divide na largura: seriam mais desenhos para quase o mesmo corte de vista.
  const bool whole = relief.caves().empty();
  const std::uint32_t wide = whole && cut.columns <= side * 3 ? cut.columns : side;
  const std::uint32_t deep = whole && wide == side && cut.rows <= side * 3 ? cut.rows : side;
  ModelFile out;
  out.ground = relief.ground();
  out.parts.reserve(static_cast<std::size_t>((cut.columns / wide) + 1) * ((cut.rows / deep) + 1));
  for (std::uint32_t row = 0; row < cut.rows; row += deep) {
    for (std::uint32_t column = 0; column < cut.columns; column += wide) {
      const GroundPatch patch{.column = column,
                              .row = row,
                              .across = std::min(wide, cut.columns - column),
                              .along = std::min(deep, cut.rows - row)};
      out.parts.push_back(isBored(relief, patch, relief.caves())
                              ? boredPart(relief, patch, nullptr, relief.caves())
                              : partAt(relief, patch));
    }
  }
  return out;
}

Solid solidOf(const Relief& relief) {
  if (!relief.caves().empty()) {
    // Um chão com cavernas não cabe em uma grade de alturas: vai em triângulos.
    Solid out;
    for (const ModelPart& part : modelOf(relief).parts) addTo(out, part, {});
    return out;
  }
  HeightGrid grid{.columns = relief.cut().columns + std::size_t{1},
                  .rows = relief.cut().rows + std::size_t{1},
                  .stepX = relief.stepX(),
                  .stepZ = relief.stepZ(),
                  .heights = {}};
  grid.heights.reserve(grid.columns * grid.rows);
  for (std::uint32_t row = 0; row < grid.rows; ++row) {
    for (std::uint32_t column = 0; column < grid.columns; ++column)
      grid.heights.push_back(relief.height(column, row));
  }
  Solid out;
  out.grid = std::move(grid);
  return out;
}

ModelFile chunkOf(const Relief& relief, std::uint32_t column, std::uint32_t row, const GroundEdits& edits) {
  ModelFile out;
  out.ground = relief.ground();
  const GroundPatch patch = patchAt(relief, column, row);
  const std::vector<Bore> bores = allBores(relief, edits);
  ModelPart part = isBored(relief, patch, bores) ? boredPart(relief, patch, &edits.dents, bores)
                                                 : partAt(relief, patch, &edits.dents);
  const Vec3 corner{static_cast<float>(column) * relief.stepX(), 0, static_cast<float>(row) * relief.stepZ()};
  for (Vertex& vertex : part.vertices) vertex.at = vertex.at - corner;
  out.parts.push_back(std::move(part));
  return out;
}

Solid solidOf(const Relief& relief, std::uint32_t column, std::uint32_t row, const GroundEdits& edits) {
  const GroundPatch patch = patchAt(relief, column, row);
  const std::vector<Bore> bores = allBores(relief, edits);
  if (isBored(relief, patch, bores)) {
    Solid out;
    addTo(out, boredPart(relief, patch, &edits.dents, bores),
          {static_cast<float>(column) * relief.stepX(), 0, static_cast<float>(row) * relief.stepZ()});
    return out;
  }
  const auto [left, top, across, along] = patch;
  HeightGrid grid{.columns = across + std::size_t{1},
                  .rows = along + std::size_t{1},
                  .stepX = relief.stepX(),
                  .stepZ = relief.stepZ(),
                  .heights = {}};
  for (std::uint32_t z = 0; z <= along; ++z) {
    for (std::uint32_t x = 0; x <= across; ++x)
      grid.heights.push_back(relief.height(left + x, top + z) +
                             edits.dents.at(static_cast<int>(x), static_cast<int>(z)));
  }
  Solid out;
  out.grid = std::move(grid);
  return out;
}

}  // namespace adam
