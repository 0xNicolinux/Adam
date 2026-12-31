#include "render/preparer.hpp"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "base/error.hpp"
#include "base/hash.hpp"
#include "base/hdr.hpp"
#include "base/image.hpp"
#include "base/png.hpp"
#include "estado/model.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"
#include "gpu/gpu.hpp"
#include "render/levels.hpp"
#include "render/models.hpp"
#include "render/pack.hpp"
#include "render/shrink.hpp"
#include "render/skylight.hpp"

namespace adam {
namespace {

// Muda quando o jeito de reduzir ou comprimir muda: as guardadas deixam de valer.
constexpr std::uint64_t packing = 1;

// A mesma imagem pode servir de cor e de relevo.
std::string suffixOf(Meaning meaning) {
  if (meaning == Meaning::around) return ".ceu";
  return meaning == Meaning::color ? ".cor" : (meaning == Meaning::relief ? ".relevo" : ".acabamento");
}

// A esfera em volta de um pedaço: é por ela que o quadro deixa de fora o que não aparece.
void surround(const ModelPart& part, ReadyPart& out) {
  if (part.vertices.empty()) return;
  Vec3 low = part.vertices.front().at;
  Vec3 high = low;
  for (const Vertex& vertex : part.vertices) {
    low = {std::min(low.x, vertex.at.x), std::min(low.y, vertex.at.y), std::min(low.z, vertex.at.z)};
    high = {std::max(high.x, vertex.at.x), std::max(high.y, vertex.at.y), std::max(high.z, vertex.at.z)};
  }
  out.center = (low + high) * 0.5F;
  for (const Vertex& vertex : part.vertices)
    out.radius = std::max(out.radius, length(vertex.at - out.center));
}

struct InsideKey {
  std::string model;
  std::size_t image = 0;
};
std::optional<InsideKey> insideOf(const std::string& name) {
  const std::size_t mark = name.rfind('#');
  if (mark == std::string::npos) return std::nullopt;
  InsideKey out{.model = name.substr(0, mark)};
  const char* const end = name.data() + name.size();
  const auto read = std::from_chars(name.data() + mark + 1, end, out.image);
  return read.ec == std::errc() && read.ptr == end ? std::optional(out) : std::nullopt;
}

Result<ModelFile> builtIn(const std::string& name) {
  auto shape = builtInModel(name);
  if (!shape) {
    return std::unexpected(Error{std::format(
        "modelo desconhecido: {}. Há sprite, box, sphere, ring, cylinder, capsule e ramp, e arquivos .glb, "
        ".map.luau, .terrain.luau e .sprite.luau",
        name)});
  }
  ModelFile file;
  file.parts.push_back(*std::move(shape));
  return file;
}

Result<ReadyTexture> ready(Result<Staged> data, bool whole) {
  if (!data) return std::unexpected(std::move(data).error());
  return ReadyTexture{.data = *std::move(data), .whole = whole};
}

}  // namespace

std::string imageInside(const std::string& model, std::size_t image) {
  return std::format("{}#{}", model, image);
}

Result<ReadyTexture> Preparer::makeTexture(const TextureKey& key) const {
  const auto& [name, meaning] = key;
  if (meaning == Meaning::around) {
    const auto file = read_(name);
    if (!file) return std::unexpected(file.error());
    const auto photo = readHdr(std::as_bytes(std::span(*file)));
    if (!photo) return std::unexpected(Error{photo.error().message, name});
    return ready(gpu_.stage(skyLevels(*photo)), false);
  }
  const auto stage = [&](const std::string& png) -> Result<ReadyTexture> {
    const std::uint64_t key = hashBytes(std::as_bytes(std::span(png))) + packing;
    const std::string kept = name + suffixOf(meaning);
    if (const auto known = stash_.find(kept, key)) {
      if (const auto packed = readPacked(*known)) return ready(gpu_.stage(*packed), isWhole(*packed));
    }
    auto image = readPng(std::as_bytes(std::span(png)));
    if (!image) return std::unexpected(Error{image.error().message, name});
    const std::vector<Image> levels = shrink(*std::move(image), meaning);
    const auto packed = pack(levels, meaning);
    if (!packed) return ready(gpu_.stage(levels), isWhole(levels.front()));
    const std::string bytes = written(*packed);
    stash_.keep(kept, key, std::as_bytes(std::span(bytes)));
    return ready(gpu_.stage(*packed), isWhole(*packed));
  };
  if (const auto inside = insideOf(name)) {
    const auto model = find_(inside->model);
    if (!model) return std::unexpected(model.error());
    if (*model != nullptr && inside->image < (*model)->images.size())
      return stage((*model)->images[inside->image]);
  }
  const auto file = read_(name);
  return file ? stage(*file) : std::unexpected(file.error());
}

Result<ReadyPart> Preparer::makePart(const ModelPart& part) const {
  auto vertices = gpu_.stage(std::as_bytes(std::span(part.vertices)));
  if (!vertices) return std::unexpected(std::move(vertices).error());
  ReadyPart round;
  surround(part, round);
  Levels levels = simplified(part, round.radius);
  auto indices = gpu_.stage(std::as_bytes(std::span(levels.indices)));
  if (!indices) return std::unexpected(std::move(indices).error());
  ReadyPart out{.vertices = *std::move(vertices),
                .indices = *std::move(indices),
                .holds = {},
                .levels = std::move(levels.all),
                .image = part.image,
                .relief = part.relief,
                .finish = part.finish,
                .tint = part.tint,
                .gloss = part.gloss,
                .metal = part.metal,
                .soft = part.soft,
                .repeats = part.repeats,
                .center = round.center,
                .radius = round.radius};
  if (part.holds.empty()) return out;
  auto holds = gpu_.stage(std::as_bytes(std::span(part.holds)));
  if (!holds) return std::unexpected(std::move(holds).error());
  out.holds = *std::move(holds);
  return out;
}

Result<ReadyModel> Preparer::makeModel(const std::string& name) {
  const auto found = find_(name);
  if (!found) return std::unexpected(found.error());
  ModelFile own;
  if (*found == nullptr) {
    auto shape = builtIn(name);
    if (!shape) return std::unexpected(std::move(shape).error());
    own = *std::move(shape);
  }
  const ModelFile& file = *found == nullptr ? own : **found;
  ReadyModel out{
      .parts = {}, .ground = file.ground, .imagesFrom = file.imagesFrom.empty() ? name : file.imagesFrom};
  out.parts.reserve(file.parts.size());
  float whole = 0;
  for (const ModelPart& part : file.parts) {
    // Antes do modelo: quando ele estiver pronto, as imagens dele já estão.
    if (part.image) prepareTexture({imageInside(out.imagesFrom, *part.image), Meaning::color});
    if (part.relief) prepareTexture({imageInside(out.imagesFrom, *part.relief), Meaning::relief});
    if (part.finish) prepareTexture({imageInside(out.imagesFrom, *part.finish), Meaning::finish});
    auto ready = makePart(part);
    if (!ready) return std::unexpected(std::move(ready).error());
    out.size += ready->vertices.size() + ready->indices.size();
    out.parts.push_back(*std::move(ready));
    for (const Vertex& vertex : part.vertices) whole = std::max(whole, length(vertex.at));
  }
  // Quem segue ossos vai longe do próprio repouso: vale a esfera do modelo inteiro.
  for (ReadyPart& part : out.parts) {
    if (part.holds) part.radius = whole;
  }
  return out;
}

void Preparer::prepareTexture(const TextureKey& key) {
  if (!key.first.empty()) textures_.prepare(key, [&] { return makeTexture(key); });
}

void Preparer::prepareModel(const std::string& name) {
  models_.prepare(name, [&] { return makeModel(name); });
  const auto file = find_(name);
  if (!file || *file == nullptr) return;
  const std::optional<Ground>& ground = (*file)->ground;
  if (!ground) return;
  for (const std::string& paint : ground->paints) prepareTexture({paint, Meaning::color});
  for (const GroundLayer& layer : ground->layers) {
    prepareTexture({layer.image, Meaning::color});
    prepareTexture({layer.relief, Meaning::relief});
  }
}

Result<ReadyTexture> Preparer::texture(const TextureKey& key) {
  return textures_.take(key, [&] { return makeTexture(key); });
}

Result<ReadyModel> Preparer::model(const std::string& name) {
  return models_.take(name, [&] { return makeModel(name); });
}

namespace {

bool comesFrom(const TextureKey& key, const std::string& name) {
  return key.first == name || key.first.starts_with(name + "#");
}

}  // namespace

void Preparer::again(const std::string& name) {
  textures_.again([&](const TextureKey& key) { return comesFrom(key, name); });
  models_.again([&](const std::string& model) { return model == name; });
}

void Preparer::forget(const std::string& name) {
  textures_.forget([&](const TextureKey& key) { return comesFrom(key, name); });
  models_.forget([&](const std::string& model) { return model == name; });
}

}  // namespace adam
