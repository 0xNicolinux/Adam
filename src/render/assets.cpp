#include "render/assets.hpp"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <map>
#include <optional>
#include <string>
#include <utility>

#include "base/error.hpp"
#include "estado/model.hpp"
#include "gpu/gpu.hpp"
#include "gpu/types.hpp"
#include "render/levels.hpp"
#include "render/preparer.hpp"
#include "render/shrink.hpp"

namespace adam {
namespace {

// Bytes por quadro: até uns dois milésimos de segundo de cópia em uma placa comum.
constexpr std::size_t perFrame = std::size_t{16} << 20U;
// O que apareceu há até dois segundos ainda pode voltar.
constexpr std::uint64_t recent = 120;

}  // namespace

Result<TextureId> Assets::texture(const std::string& name, Meaning meaning) {
  if (name.empty()) return TextureId{};
  const auto known = textures_.find({name, meaning});
  if (known != textures_.end()) {
    known->second.used = frame_;
    return known->second.id;
  }
  const auto ready = late_.late(name, noticed, [&] { return preparer_->texture({name, meaning}); });
  if (!ready) return std::unexpected(ready.error());
  const std::size_t size = ready->data.size();
  moved_ += size;
  auto loaded = gpu_->texture(ready->data);
  if (!loaded) return loaded;
  loaded->whole = ready->whole;
  held_ += size;
  textures_.emplace(std::pair(name, meaning), Texture{.id = *loaded, .size = size, .used = frame_});
  return loaded;
}

Result<LoadedPart> Assets::upload(const ReadyPart& part) {
  const auto vertices = gpu_->buffer(part.vertices);
  if (!vertices) return std::unexpected(vertices.error());
  const auto indices = gpu_->buffer(part.indices);
  if (!indices) return std::unexpected(indices.error());
  LoadedPart loaded{.vertices = *vertices,
                    .indices = *indices,
                    .holds = {},
                    .corners = static_cast<std::uint32_t>(part.vertices.size() / sizeof(Vertex)),
                    .levels = part.levels,
                    .solid = {},
                    .image = {},
                    .relief = {},
                    .finish = {},
                    .tint = part.tint,
                    .gloss = part.gloss,
                    .metal = part.metal,
                    .soft = part.soft,
                    .repeats = part.repeats,
                    .center = part.center,
                    .radius = part.radius};
  if (part.holds) {
    const auto holds = gpu_->buffer(*part.holds);
    if (!holds) return std::unexpected(holds.error());
    loaded.holds = *holds;
  }
  return loaded;
}

Result<LoadedModel> Assets::uploadAll(const ReadyModel& ready) {
  const auto inside = [&](std::optional<std::size_t> image, Meaning meaning) -> Result<TextureId> {
    return image ? texture(imageInside(ready.imagesFrom, *image), meaning) : TextureId{};
  };
  LoadedModel model{.parts = {}, .ground = ready.ground};
  model.parts.reserve(ready.parts.size());
  for (const ReadyPart& part : ready.parts) {
    auto loaded = upload(part);
    if (!loaded) return std::unexpected(loaded.error());
    const auto image = inside(part.image, Meaning::color);
    if (!image) return std::unexpected(image.error());
    const auto relief = inside(part.relief, Meaning::relief);
    if (!relief) return std::unexpected(relief.error());
    const auto finish = inside(part.finish, Meaning::finish);
    if (!finish) return std::unexpected(finish.error());
    loaded->image = *image;
    loaded->relief = *relief;
    loaded->finish = *finish;
    model.parts.push_back(*loaded);
  }
  moved_ += ready.size;
  return model;
}

Result<void> Assets::drop(const Texture& texture) {
  held_ -= texture.size;
  return gpu_->release(texture.id);
}

Result<void> Assets::drop(const Model& model) {
  held_ -= model.size;
  for (const LoadedPart& part : model.loaded.parts) {
    if (auto done = gpu_->release(part.vertices); !done) return done;
    if (auto done = gpu_->release(part.indices); !done) return done;
    if (part.solid) {
      held_ -= gpu_->size(*part.solid);
      if (auto done = gpu_->release(*part.solid); !done) return done;
    }
    if (!part.holds) continue;
    if (auto done = gpu_->release(*part.holds); !done) return done;
  }
  return {};
}

Result<void> Assets::makeRoom() {
  if (held_ <= limit_) return {};
  // Do que está parado há mais tempo ao mais novo. A imagem de dentro de um modelo sai com ele.
  std::multimap<std::uint64_t, std::string> idle;
  for (const auto& [key, texture] : textures_) {
    if (texture.used + recent < frame_ && !key.first.contains('#')) idle.emplace(texture.used, key.first);
  }
  for (const auto& [name, model] : models_) {
    if (model.used + recent < frame_) idle.emplace(model.used, name);
  }
  for (const auto& [used, name] : idle) {
    if (held_ <= limit_ / 10 * 9) return {};
    const auto model = models_.extract(name);
    if (!model.empty()) {
      if (auto done = drop(model.mapped()); !done) return done;
    }
    for (const auto& [key, texture] : takeFrom(name)) {
      if (auto done = drop(texture); !done) return done;
    }
    preparer_->again(name);
  }
  return {};
}

// Cada mudança em um mapa faz um pedaço com outro nome: o antigo não volta, a não ser que a partida volte.
Result<void> Assets::dropChunks() {
  for (auto at = models_.begin(); at != models_.end();) {
    const auto here = at++;
    if (!here->first.contains('@') || here->second.used + recent >= frame_) continue;
    if (auto done = drop(here->second); !done) return done;
    preparer_->again(here->first);
    models_.erase(here);
  }
  return {};
}

Result<void> Assets::settle() {
  moved_ = 0;
  ++frame_;
  if (frame_ % 64 == 0) {
    if (auto done = dropChunks(); !done) return done;
  }
  if (auto done = makeRoom(); !done) return done;
  for (const auto& [name, meaning] : preparer_->readyTextures()) {
    if (moved_ >= perFrame) return {};
    if (const auto done = texture(name, meaning); !done) return std::unexpected(done.error());
  }
  for (const std::string& name : preparer_->readyModels()) {
    if (moved_ >= perFrame) return {};
    const auto done = model(name);
    if (!done) return std::unexpected(done.error());
    if (!raising_) continue;
    // Deixar para quando ele aparecer juntaria as formas de uma cena inteira em um quadro só.
    for (std::size_t part = 0; part < (*done)->parts.size(); ++part) {
      if ((*done)->parts[part].holds) continue;
      if (const auto raised = this->raised(name, part); !raised) return std::unexpected(raised.error());
    }
  }
  return {};
}

Result<const LoadedModel*> Assets::model(const std::string& name) {
  const auto known = models_.find(name);
  if (known != models_.end()) {
    known->second.used = frame_;
    return &known->second.loaded;
  }
  const auto ready = late_.late(name, noticed, [&] { return preparer_->model(name); });
  if (!ready) return std::unexpected(ready.error());
  auto model = uploadAll(*ready);
  if (!model) return std::unexpected(std::move(model).error());
  held_ += ready->size;
  const Model own{.loaded = *std::move(model), .size = ready->size, .used = frame_};
  return &models_.emplace(name, own).first->second.loaded;
}

Result<Assets::Raised> Assets::raised(const std::string& model, std::size_t part) {
  // Um reflexo não mostra a diferença, e a árvore de uma malha enorme ocuparia mais que ela.
  constexpr std::uint32_t most = 40'000;
  raising_ = true;
  if (auto known = this->model(model); !known) return std::unexpected(known.error());
  LoadedPart& own = models_.at(model).loaded.parts.at(part);
  const Level& level = levelWithin(own.levels, most);
  if (!own.solid) {
    const auto solid = gpu_->solid({.vertices = own.vertices,
                                    .indices = own.indices,
                                    .stride = sizeof(Vertex),
                                    .corners = own.corners,
                                    .first = level.first,
                                    .count = level.count});
    if (!solid) return std::unexpected(solid.error());
    own.solid = *solid;
    held_ += gpu_->size(*solid);
  }
  return Raised{.solid = *own.solid, .level = level};
}

Result<void> Assets::renew(const std::string& name) {
  preparer_->forget(name);
  for (const Meaning meaning : {Meaning::color, Meaning::relief, Meaning::finish}) {
    auto old = textures_.extract({name, meaning});
    if (old.empty()) continue;
    const auto loaded = texture(name, meaning);
    if (!loaded) {
      textures_.insert(std::move(old));
      return std::unexpected(loaded.error());
    }
    if (auto done = drop(old.mapped()); !done) return done;
  }
  if (models_.contains(name)) return renewModel(name);
  // As imagens que os pedaços de um mapa dividem não são de nenhum modelo à vista.
  for (const auto& [key, image] : takeFrom(name)) {
    if (auto done = drop(image); !done) return done;
  }
  return {};
}

// A imagem com este nome e as que vieram de dentro do modelo com este nome.
Assets::Textures Assets::takeFrom(const std::string& name) {
  Textures out;
  for (auto at = textures_.begin(); at != textures_.end();) {
    const auto here = at++;
    if (here->first.first == name || here->first.first.starts_with(name + "#"))
      out.insert(textures_.extract(here));
  }
  return out;
}

Result<void> Assets::renewModel(const std::string& name) {
  auto old = models_.extract(name);
  Textures images = takeFrom(name);
  const auto loaded = model(name);
  if (!loaded) {
    Textures partial = takeFrom(name);
    models_.insert(std::move(old));
    textures_.merge(images);
    images = std::move(partial);
  } else if (auto done = drop(old.mapped()); !done) {
    return done;
  }
  for (const auto& [key, image] : images) {
    if (auto done = drop(image); !done) return done;
  }
  return loaded ? Result<void>{} : std::unexpected(loaded.error());
}

}  // namespace adam
