#include "jogo/library.hpp"

#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/asset.hpp"
#include "base/error.hpp"
#include "estado/block_map.hpp"
#include "estado/model.hpp"
#include "estado/moves.hpp"
#include "estado/terrain.hpp"
#include "jogo/block_model.hpp"
#include "jogo/bores.hpp"
#include "jogo/chunk_name.hpp"
#include "jogo/model_reader.hpp"
#include "jogo/relief.hpp"
#include "jogo/sprite_model.hpp"
#include "jogo/terrain_model.hpp"
#include "script/tables.hpp"

namespace adam {
namespace {

constexpr std::string_view mapEnd = ".map.luau";
constexpr std::string_view terrainEnd = ".terrain.luau";
constexpr std::string_view spriteEnd = ".sprite.luau";
constexpr std::string_view ledgesEnd = "#ledges";

Error in(const std::string& file, Error error) {
  if (error.file.empty()) error.file = file;
  return error;
}

}  // namespace

bool Library::isFile(std::string_view name) {
  return name.ends_with(".glb") || name.ends_with(mapEnd) || name.ends_with(terrainEnd) ||
         name.ends_with(spriteEnd) || isChunk(name);
}

Result<std::shared_ptr<const Library::Loaded>> Library::load(const std::string& name) {
  auto out = std::make_shared<Loaded>(Loaded{.model = {}, .from = {name}});
  Result<ModelFile> model;
  if (isChunk(name)) {
    model = loadChunk(name, out->from);
  } else if (name.ends_with(mapEnd)) {
    const auto known = map(name);
    if (!known) return std::unexpected(known.error());
    const auto images = pictures((*known)->image, (*known)->relief, out->from);
    if (!images) return std::unexpected(images.error());
    model = modelOf(**known, *images);
  } else if (name.ends_with(spriteEnd)) {
    const auto source = read_(name);
    if (!source) return std::unexpected(source.error());
    const auto sprite = readSprite(name, *source);
    if (!sprite) return std::unexpected(sprite.error());
    const auto images = pictures(sprite->image, sprite->relief, out->from);
    if (!images) return std::unexpected(images.error());
    model = modelOf(*sprite, images->image, images->relief);
  } else if (name.ends_with(terrainEnd)) {
    const auto ground = relief(name);
    if (!ground) return std::unexpected(ground.error());
    model = modelOf(**ground);
    out->from.insert((*ground)->file());
  } else {
    const auto file = read_(name);
    if (!file) return std::unexpected(file.error());
    model = readModel(*file);
  }
  if (!model) return std::unexpected(in(name, std::move(model).error()));
  out->model = *std::move(model);
  return out;
}

Result<std::shared_ptr<const BlockMap>> Library::map(const std::string& name) {
  return maps_.get(name, [&]() -> Result<std::shared_ptr<const BlockMap>> {
    const auto source = read_(name);
    if (!source) return std::unexpected(source.error());
    auto map = readBlockMap(name, *source);
    if (!map) return std::unexpected(std::move(map).error());
    complete(*map);
    return std::make_shared<const BlockMap>(*std::move(map));
  });
}

Result<std::shared_ptr<const Relief>> Library::relief(const std::string& name) {
  return reliefs_.get(name, [&]() -> Result<std::shared_ptr<const Relief>> {
    const auto source = read_(name);
    if (!source) return std::unexpected(source.error());
    const auto terrain = readTerrain(name, *source);
    if (!terrain) return std::unexpected(terrain.error());
    const auto heights = read_(terrain->heights);
    if (!heights) return std::unexpected(heights.error());
    auto relief = Relief::read(*terrain, *heights);
    if (!relief) return std::unexpected(in(name, std::move(relief).error()));
    return std::make_shared<const Relief>(*std::move(relief));
  });
}

namespace {

Error broken(const std::string& name) { return Error{"pedaço de mapa desconhecido", name}; }

std::optional<GroundEdits> editsOf(const ChunkName& chunk, const Relief& relief) {
  GroundEdits edits(relief.side());
  const auto within = [&](int at, std::uint32_t whole) {
    return static_cast<std::uint32_t>(at) * relief.side() < whole;
  };
  if (!within(chunk.x, relief.cut().columns) || !within(chunk.along, relief.cut().rows)) return std::nullopt;
  return edits.read(chunk.edits) ? std::optional(std::move(edits)) : std::nullopt;
}

}  // namespace

// O mapa inteiro com as trocas deste pedaço.
Result<BlockMap> Library::edited(const ChunkName& chunk) {
  const auto whole = map(chunk.file);
  if (!whole) return std::unexpected(whole.error());
  BlockMap out = **whole;
  const auto edits = readEdits(chunk.edits, {.x = chunk.x, .along = chunk.along}, out.floor);
  if (!edits) return std::unexpected(broken(chunk.text()));
  for (const BlockEdit& edit : *edits) {
    if (char* const letter = letterAt(out, edit.cell)) {
      *letter = edit.letter;
    } else {
      out.grown[{edit.cell.x, edit.cell.y, edit.cell.z}] = edit.letter;
    }
  }
  return out;
}

Result<ModelFile> Library::loadChunk(const std::string& name, std::set<std::string>& from) {
  const auto chunk = readChunkName(name);
  if (!chunk) return std::unexpected(broken(name));
  from.insert(chunk->file);
  if (chunk->file.ends_with(terrainEnd)) {
    const auto ground = relief(chunk->file);
    if (!ground) return std::unexpected(ground.error());
    const auto edits = editsOf(*chunk, **ground);
    if (!edits) return std::unexpected(broken(name));
    from.insert((*ground)->file());
    const std::uint32_t side = (*ground)->side();
    return chunkOf(**ground, static_cast<std::uint32_t>(chunk->x) * side,
                   static_cast<std::uint32_t>(chunk->along) * side, *edits);
  }
  const auto now = edited(*chunk);
  if (!now) return std::unexpected(now.error());
  if (chunk->isSheet) {
    const auto images = pictures(now->image, now->relief, from);
    if (!images) return std::unexpected(images.error());
    return sheetOf(*now, *images);
  }
  auto model = chunkOf(*now, {.x = chunk->x, .along = chunk->along});
  if (model) model->imagesFrom = ChunkName{.file = chunk->file, .edits = {}, .isSheet = true}.text();
  return model;
}

Result<Solid> Library::chunkSolid(const std::string& name, bool ledges) {
  const auto chunk = readChunkName(name);
  if (!chunk || chunk->isSheet) return std::unexpected(broken(name));
  if (chunk->file.ends_with(terrainEnd)) {
    const auto ground = relief(chunk->file);
    if (!ground) return std::unexpected(ground.error());
    const auto edits = editsOf(*chunk, **ground);
    if (!edits) return std::unexpected(broken(name));
    const std::uint32_t side = (*ground)->side();
    return solidOf(**ground, static_cast<std::uint32_t>(chunk->x) * side,
                   static_cast<std::uint32_t>(chunk->along) * side, *edits);
  }
  const auto now = edited(*chunk);
  if (!now) return std::unexpected(now.error());
  return solidOf(*now, ledges, {.x = chunk->x, .along = chunk->along});
}

Result<BlockImages> Library::pictures(const std::string& image, const std::string& relief,
                                      std::set<std::string>& from) const {
  BlockImages out;
  for (const auto& [file, target] : {std::pair{&image, &out.image}, {&relief, &out.relief}}) {
    if (file->empty()) continue;
    auto bytes = read_(*file);
    if (!bytes) return std::unexpected(std::move(bytes).error());
    *target = *std::move(bytes);
    from.insert(*file);
  }
  return out;
}

Result<std::shared_ptr<const Moves>> Library::moves(const std::string& name) {
  return moves_.get(name, [&]() -> Result<std::shared_ptr<const Moves>> {
    const auto source = read_(name);
    if (!source) return std::unexpected(source.error());
    auto moves = readMoves(name, *source);
    if (!moves) return std::unexpected(std::move(moves).error());
    return std::make_shared<const Moves>(*std::move(moves));
  });
}

Result<const ModelFile*> Library::model(const std::string& name) {
  // Cada mudança em um mapa faz pedaços com nomes novos: de tempos em tempos, os antigos saem. Só a thread
  // principal pede pedaços.
  const bool chunk = isChunk(name);
  if (chunk && chunks_ >= 512) {
    models_.forget([](const std::string& known) { return isChunk(known); });
    chunks_ = 0;
  }
  const auto loaded = models_.get(name, [&] {
    if (chunk) ++chunks_;
    return load(name);
  });
  if (!loaded) return std::unexpected(loaded.error());
  return &(*loaded)->model;
}

Result<Solid> Library::solid(const std::string& name) {
  const bool ledges = name.ends_with(ledgesEnd);
  const std::string file = ledges ? name.substr(0, name.size() - ledgesEnd.size()) : name;
  if (isChunk(file)) return chunkSolid(file, ledges);
  if (file.ends_with(mapEnd)) {
    const auto known = map(file);
    if (!known) return std::unexpected(known.error());
    Solid out = solidOf(**known, ledges);
    if (out.indices.empty())
      return std::unexpected(
          Error{ledges ? "o mapa não tem lajes" : "o mapa não tem blocos que segurem", file});
    return out;
  }
  if (file.ends_with(terrainEnd)) {
    const auto ground = relief(file);
    if (!ground) return std::unexpected(ground.error());
    return solidOf(**ground);
  }
  const auto whole = model(name);
  if (!whole) return std::unexpected(whole.error());
  Solid out;
  for (const ModelPart& part : (*whole)->parts) {
    const auto first = static_cast<std::uint32_t>(out.points.size());
    for (const Vertex& vertex : part.vertices) out.points.push_back(vertex.at);
    for (const std::uint32_t index : part.indices) out.indices.push_back(first + index);
  }
  return out;
}

Result<std::vector<std::string>> Library::renew(const std::string& name) {
  std::vector<std::string> out;
  // O que está em uso continua inteiro com quem o pegou.
  moves_.forget([&](const std::string& known) { return known == name; });
  maps_.forget([&](const std::string& known) { return known == name; });
  for (const std::string& ground : reliefs_.ready()) {
    const auto known = relief(ground);
    if (known && (ground == name || (*known)->file() == name))
      reliefs_.forget([&](const std::string& other) { return other == ground; });
  }
  for (const std::string& model : models_.ready()) {
    const auto old = models_.get(model, [&] { return load(model); });
    if (!old || !(*old)->from.contains(name)) continue;
    const auto now = load(model);
    if (!now) return std::unexpected(now.error());
    models_.put(model, *now);
    out.push_back(model);
  }
  return out;
}

}  // namespace adam
