#include "jogo/carvings.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/error.hpp"
#include "estado/block_map.hpp"
#include "estado/columns.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"
#include "estado/terrain.hpp"
#include "estado/world.hpp"
#include "jogo/block_grid.hpp"
#include "jogo/bores.hpp"
#include "jogo/chunk_name.hpp"
#include "jogo/library.hpp"
#include "jogo/relief.hpp"

namespace adam {
namespace {

constexpr std::size_t mostBores = 256;
constexpr int farthest = 1'000'000;  // até onde um mapa cresce, em casas
constexpr int mostLayers = 60;       // as que cabem em uma letra do nome do pedaço

// Um ponto da cena visto do canto do mapa.
Vec3 inside(const EntityView& carve, Vec3 at) {
  return inverse(quatFrom(carve.vector("turn"))) * (at - carve.vector("at"));
}

// A casa em que um ponto está. Pode ser fora do mapa.
Cell cellAt(const BlockMap& map, Vec3 at) {
  const Vec3 half = BlockGrid(map).half();
  const auto along = [](float v, float side) { return static_cast<int>(std::floor(v / side)); };
  const int x = along(at.x, half.x * 2);
  const int y = along(at.y, half.y * 2);
  if (map.floor) return {x, y, along(at.z, half.z * 2)};
  // De lado, a primeira camada fica em volta de z = 0.
  return {x, y, map.depth > 0 ? static_cast<int>(std::lround(at.z / map.depth)) - 1 : -1};
}

bool same(Cell a, Cell b) { return a.x == b.x && a.y == b.y && a.z == b.z; }

// A casa está no pedaço ou encosta nele?
bool touches(BlockChunk chunk, Cell cell, bool floor) {
  const auto near = [](int at, int first) { return at >= first - 1 && at <= first + BlockChunk::side; };
  return near(cell.x, chunk.x * BlockChunk::side) &&
         near(floor ? cell.z : cell.y, chunk.along * BlockChunk::side);
}

bool hasLedges(const BlockMap& map) {
  return std::ranges::any_of(map.blocks,
                             [](const auto& known) { return known.second.shape == BlockShape::ledge; });
}

void place(EntityFields& piece, const EntityView& carve) {
  const Vec3 turn = carve.vector("turn");
  piece.set("at", carve.vector("at") + quatFrom(turn) * piece.vector("chunkFrom"));
  piece.set("turn", turn);
}

}  // namespace

std::vector<EntityId> Carvings::piecesOf(EntityId carve) const {
  std::vector<EntityId> out;
  world_.each(World::bit(engineComponent(world_, "chunk")), out);
  std::erase_if(out, [&](EntityId id) { return EntityView(world_, id).get<EntityId>("chunkOf") != carve; });
  return out;
}

Result<void> Carvings::makePiece(EntityId carve, const std::string& name, Vec3 offset, bool ledges) {
  const auto id = world_.spawn();
  if (!id) return std::unexpected(Error{"não cabem mais objetos na partida"});
  world_.add(*id, engineComponent(world_, "chunk"));
  EntityFields piece(world_, *id);
  piece.set("chunkOf", carve);
  piece.set("chunkFrom", offset);
  piece.set("chunkLedges", ledges);
  place(piece, EntityView(world_, carve));
  return become(*id, name);
}

Result<void> Carvings::become(EntityId id, const std::string& name) {
  EntityFields piece(world_, id);
  const auto text = world_.text(name);
  if (!text) return std::unexpected(Error{"textos demais na partida"});
  piece.set("chunkName", *text);
  const bool ledges = piece.get<bool>("chunkLedges");
  const auto known = library_.solid(ledges ? name + "#ledges" : name);
  if (!known) return std::unexpected(known.error());
  const EntityView carve(world_, piece.get<EntityId>("chunkOf"));
  const std::uint32_t body = engineComponent(world_, "body");
  if (!known->grid && known->indices.empty()) {
    world_.remove(id, body);
  } else {
    if (!world_.has(id, body)) {
      world_.add(id, body);
      piece.setText("kind", "fixed");
      piece.setText("shape", "mesh");
      piece.setText("group", carve.text("carveGroup"));
      piece.set("friction", carve.number("carveFriction"));
    }
    piece.setText("solid", ledges ? name + "#ledges" : name);
  }
  if (ledges) return {};
  const std::uint32_t look = engineComponent(world_, "look");
  if (!world_.has(id, look)) world_.add(id, look);
  piece.set("model", *text);
  return {};
}

Result<void> Carvings::openMap(EntityId carve, const std::string& file) {
  const auto map = library_.map(file);
  if (!map) return std::unexpected(map.error());
  if ((*map)->layers.size() > mostLayers)
    return std::unexpected(Error{std::format("um mapa que muda tem até {} camadas", mostLayers), file});
  const BlockChunk count = BlockGrid(**map).chunks();
  const bool ledges = hasLedges(**map);
  for (int along = 0; along < count.along; ++along) {
    for (int x = 0; x < count.x; ++x) {
      const std::string name = ChunkName{.file = file, .x = x, .along = along, .edits = {}}.text();
      if (auto done = makePiece(carve, name, {}, false); !done) return done;
      if (!ledges) continue;
      if (auto done = makePiece(carve, name, {}, true); !done) return done;
    }
  }
  return {};
}

Result<void> Carvings::openGround(EntityId carve, const std::string& file) {
  const auto ground = library_.relief(file);
  if (!ground) return std::unexpected(ground.error());
  const Relief& relief = **ground;
  for (std::uint32_t row = 0; row < relief.cut().rows; row += relief.side()) {
    for (std::uint32_t column = 0; column < relief.cut().columns; column += relief.side()) {
      const std::string name = ChunkName{
          .file = file,
          .x = static_cast<int>(column / relief.side()),
          .along = static_cast<int>(row / relief.side()),
          .edits = {}}.text();
      const Vec3 from{static_cast<float>(column) * relief.stepX(), 0,
                      static_cast<float>(row) * relief.stepZ()};
      if (auto done = makePiece(carve, name, from, false); !done) return done;
    }
  }
  return {};
}

Result<void> Carvings::open(EntityId id) {
  EntityFields carve(world_, id);
  if (carve.get<bool>("carveOpen")) return {};
  carve.set("carveOpen", true);
  const std::string file(carve.text("carveFile"));
  if (file.ends_with(".map.luau")) return openMap(id, file);
  if (file.ends_with(".terrain.luau")) return openGround(id, file);
  return std::unexpected(
      Error{std::format("carve pede um .map.luau ou .terrain.luau em carveFile, e não “{}”", file)});
}

Result<std::shared_ptr<const BlockMap>> Carvings::mapOf(EntityId id) {
  if (auto done = open(id); !done) return std::unexpected(done.error());
  const std::string file(EntityView(world_, id).text("carveFile"));
  if (!file.ends_with(".map.luau")) return std::unexpected(Error{"este é um terreno: use carve.dig", file});
  return library_.map(file);
}

Result<char> Carvings::get(EntityId id, Vec3 at) {
  const auto map = mapOf(id);
  if (!map) return std::unexpected(map.error());
  const Cell cell = cellAt(**map, inside(EntityView(world_, id), at));
  // O mapa pertence a todos: só leitura.
  char found = BlockGrid(**map).letter(cell);
  for (const EntityId piece : piecesOf(id)) {
    const auto name = readChunkName(EntityView(world_, piece).text("chunkName"));
    if (!name) continue;
    const BlockChunk chunk{.x = name->x, .along = name->along};
    if (!touches(chunk, cell, (*map)->floor)) continue;
    const auto edits = readEdits(name->edits, chunk, (*map)->floor);
    if (!edits) continue;
    const auto edit = std::ranges::find_if(*edits, [&](const BlockEdit& e) { return same(e.cell, cell); });
    if (edit != edits->end()) found = edit->letter;
    break;
  }
  return found == 0 ? '.' : found;
}

// Fora do arquivo, o mapa cresce: faz o pedaço em que esta casa cai, se ele ainda não existe.
Result<void> Carvings::grow(EntityId id, const BlockMap& map, Cell cell) {
  const auto part = [](int at) {
    return at >= 0 ? at / BlockChunk::side : ((at + 1) / BlockChunk::side) - 1;
  };
  const BlockChunk chunk{.x = part(cell.x), .along = part(map.floor ? cell.z : cell.y)};
  std::vector<BlockEdit> near;  // o que já mudou ao lado muda também as faces dele
  for (const EntityId piece : piecesOf(id)) {
    const auto name = readChunkName(EntityView(world_, piece).text("chunkName"));
    if (!name) continue;
    if (name->x == chunk.x && name->along == chunk.along) return {};
    const auto edits = readEdits(name->edits, {.x = name->x, .along = name->along}, map.floor);
    if (!edits) return std::unexpected(Error{"pedaço de mapa estragado"});
    for (const BlockEdit& edit : *edits) {
      const auto known = [&](const BlockEdit& other) { return same(other.cell, edit.cell); };
      if (touches(chunk, edit.cell, map.floor) && std::ranges::none_of(near, known)) near.push_back(edit);
    }
  }
  const std::string name = ChunkName{.file = std::string(EntityView(world_, id).text("carveFile")),
                                     .x = chunk.x,
                                     .along = chunk.along,
                                     .edits = writeEdits(near, chunk, map.floor)}
                               .text();
  if (auto done = makePiece(id, name, {}, false); !done) return done;
  return hasLedges(map) ? makePiece(id, name, {}, true) : Result<void>{};
}

Result<void> Carvings::set(EntityId id, Vec3 at, char letter) {
  const auto known = mapOf(id);
  if (!known) return std::unexpected(known.error());
  const BlockMap& map = **known;
  if (letter != '.' && !map.blocks.contains(letter))
    return std::unexpected(Error{std::format("carve.set: “{}” não está em key do mapa", letter)});
  const Cell cell = cellAt(map, inside(EntityView(world_, id), at));
  const int layer = map.floor ? cell.y : -1 - cell.z;
  const int along = map.floor ? cell.z : cell.y;
  if (layer < 0 || layer >= mostLayers || std::abs(cell.x) > farthest || std::abs(along) > farthest)
    return {};  // onde nenhum mapa chega
  if (letter != '.') {
    if (auto done = grow(id, map, cell); !done) return done;
  }
  const char first = std::max(BlockGrid(map).letter(cell), '\0');
  for (const EntityId piece : piecesOf(id)) {
    auto name = readChunkName(EntityView(world_, piece).text("chunkName"));
    if (!name) continue;
    const BlockChunk chunk{.x = name->x, .along = name->along};
    if (!touches(chunk, cell, map.floor)) continue;
    auto edits = readEdits(name->edits, chunk, map.floor);
    if (!edits) return std::unexpected(Error{"pedaço de mapa estragado"});
    std::erase_if(*edits, [&](const BlockEdit& edit) { return same(edit.cell, cell); });
    if (letter != (first == 0 ? '.' : first)) edits->push_back({.cell = cell, .letter = letter});
    std::string now = writeEdits(*edits, chunk, map.floor);
    if (now == name->edits) continue;
    name->edits = std::move(now);
    if (auto done = become(piece, name->text()); !done) return done;
  }
  return {};
}

Result<void> Carvings::dig(EntityId id, Vec3 at, float radius, float depth) {
  if (auto done = open(id); !done) return done;
  const EntityView carve(world_, id);
  const std::string file(carve.text("carveFile"));
  if (!file.ends_with(".terrain.luau"))
    return std::unexpected(Error{"carve.dig é para terrenos; em um mapa, use carve.set", file});
  const auto ground = library_.relief(file);
  if (!ground) return std::unexpected(ground.error());
  const Relief& relief = **ground;
  const Vec3 middle = inside(carve, at);
  const float stepX = relief.stepX();
  const float stepZ = relief.stepZ();
  const float wide =
      std::max(radius, std::max(stepX, stepZ));  // menos que um quadrado não pegaria ponto nenhum
  for (const EntityId piece : piecesOf(id)) {
    auto name = readChunkName(EntityView(world_, piece).text("chunkName"));
    if (!name) continue;
    const int left = name->x * static_cast<int>(relief.side());
    const int top = name->along * static_cast<int>(relief.side());
    GroundEdits edits(relief.side());
    Dents& dents = edits.dents;
    const int last = dents.line() - 2;
    const auto within = [&](float v, int first, float step) {
      return v + wide > static_cast<float>(first - 1) * step &&
             v - wide < static_cast<float>(first + last) * step;
    };
    if (!within(middle.x, left, stepX) || !within(middle.z, top, stepZ)) continue;
    if (!edits.read(name->edits)) return std::unexpected(Error{"pedaço de terreno estragado"});
    for (int z = -1; z <= last; ++z) {
      for (int x = -1; x <= last; ++x) {
        const float dx = (static_cast<float>(left + x) * stepX) - middle.x;
        const float dz = (static_cast<float>(top + z) * stepZ) - middle.z;
        const float far = ((dx * dx) + (dz * dz)) / (wide * wide);
        if (far < 1) dents.add(x, z, -depth * (1 - far) * (1 - far));
      }
    }
    std::string now = edits.text();
    if (now == name->edits) continue;
    name->edits = std::move(now);
    if (auto done = become(piece, name->text()); !done) return done;
  }
  return {};
}

Result<void> Carvings::bore(EntityId id, Vec3 from, Vec3 to, float radius) {
  if (auto done = open(id); !done) return done;
  const EntityView carve(world_, id);
  const std::string file(carve.text("carveFile"));
  if (!file.ends_with(".terrain.luau"))
    return std::unexpected(Error{"carve.bore é para terrenos; em um mapa, use carve.set", file});
  const auto ground = library_.relief(file);
  if (!ground) return std::unexpected(ground.error());
  const Relief& relief = **ground;
  const Bore bore =
      rounded({.from = inside(carve, from), .to = inside(carve, to), .radius = std::max(radius, leastBore)});
  for (const EntityId piece : piecesOf(id)) {
    auto name = readChunkName(EntityView(world_, piece).text("chunkName"));
    if (!name) continue;
    const std::uint32_t column = static_cast<std::uint32_t>(name->x) * relief.side();
    const std::uint32_t row = static_cast<std::uint32_t>(name->along) * relief.side();
    const GroundPatch patch{.column = column, .row = row, .across = relief.side(), .along = relief.side()};
    if (!reaches(bore, relief, patch)) continue;
    GroundEdits edits(relief.side());
    if (!edits.read(name->edits)) return std::unexpected(Error{"pedaço de terreno estragado"});
    if (edits.bores.size() >= mostBores)
      return std::unexpected(
          Error{std::format("carve.bore: um pedaço de terreno tem até {} túneis", mostBores), file});
    edits.bores.push_back(bore);
    name->edits = edits.text();
    if (auto done = become(piece, name->text()); !done) return done;
  }
  return {};
}

Result<void> Carvings::step() {
  std::vector<EntityId> list;
  world_.each(World::bit(engineComponent(world_, "chunk")), list);
  for (const EntityId id : list) {
    EntityFields piece(world_, id);
    const auto owner = piece.get<EntityId>("chunkOf");
    if (!world_.alive(owner) || world_.leaving(owner) || !EntityView(world_, owner).has("carve")) {
      world_.destroy(id);
      continue;
    }
    place(piece, EntityView(world_, owner));
  }
  world_.each(World::bit(engineComponent(world_, "carve")), list);
  for (const EntityId id : list) {
    if (auto done = open(id); !done) return done;
  }
  return {};
}

}  // namespace adam
