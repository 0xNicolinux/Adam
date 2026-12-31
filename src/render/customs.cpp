#include "render/customs.hpp"

#include <expected>
#include <optional>
#include <string>
#include <utility>

#include "base/error.hpp"
#include "gpu/types.hpp"
#include "render/frame_data.hpp"
#include "render/pipelines.hpp"

namespace adam {

Result<Customs::Loaded> Customs::load(const std::string& name) const {
  const auto shader = make_(name);
  if (!shader) return std::unexpected(shader.error());
  Loaded out;
  if (!shader->surfaces.empty()) {
    const auto object = makeObjects(
        *gpu_, {.surfaces = shader->surfaces, .shadows = shader->shadows, .blocks = shader->blocks});
    if (!object) return std::unexpected(object.error());
    out.object = *object;
    out.object->bendReach = shader->bendReach;
    out.object->cuts = shader->cuts;
    out.object->bends = shader->bends;
  }
  if (!shader->screens.empty()) {
    const auto screen = makeScreen(*gpu_, shader->screens);
    if (!screen) return std::unexpected(screen.error());
    out.screen = *screen;
  }
  return out;
}

Customs::Loaded& Customs::find(const std::string& name) {
  const auto known = loaded_.find(name);
  if (known != loaded_.end()) return known->second;
  auto made = late_.late(name, 1, [&] { return ready_->take(name, [&] { return load(name); }); });
  if (!made) made = Loaded{.object = {}, .screen = {}, .failed = made.error()};
  return loaded_.emplace(name, *std::move(made)).first->second;
}

Result<const GamePipelines*> Customs::object(const std::string& name) {
  if (name.empty()) return nullptr;
  const Loaded& shader = find(name);
  if (shader.object) return &*shader.object;
  if (shader.failed) return std::unexpected(*shader.failed);
  return std::unexpected(Error{"para um objeto, o shader precisa de surface() ou bend()", name});
}

Result<PipelineId> Customs::screen(const std::string& name) {
  const Loaded& shader = find(name);
  if (shader.screen) return *shader.screen;
  if (shader.failed) return std::unexpected(*shader.failed);
  return std::unexpected(Error{"para screenShader, o shader precisa de screen()", name});
}

Result<void> Customs::renew() {
  // Os adiantados que ninguém usou ainda são os de antes.
  ready_->forget([&](const std::string& name) { return !loaded_.contains(name); });
  Result<void> out;
  for (auto& [name, shader] : loaded_) {
    auto made = load(name);
    if (made) {
      shader = *std::move(made);
    } else {
      out = std::unexpected(made.error());
      if (shader.failed) shader.failed = made.error();
    }
  }
  return out;
}

}  // namespace adam
