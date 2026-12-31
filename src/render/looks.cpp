#include "render/looks.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <span>
#include <string_view>
#include <tuple>
#include <vector>

#include "base/error.hpp"
#include "estado/model.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"
#include "gpu/types.hpp"
#include "render/assets.hpp"
#include "render/curve.hpp"
#include "render/customs.hpp"
#include "render/frame_data.hpp"
#include "render/scene.hpp"
#include "render/shrink.hpp"
#include "render/timeline.hpp"

namespace adam {
namespace {

// Os ossos levam o corpo para fora da esfera do modelo em repouso.
constexpr float stretched = 1.3F;
// E bend(), do shader do jogo, também: além disto, só com bendReach no arquivo dele.
constexpr float bentScale = 1.5F;
// A partir deste polimento, shaders/around.slang segue raios.
constexpr float sharpGloss = 0.45F;

Vec3 placed(const Rows& rows, Vec3 at) {
  const auto along = [&](const Row& row) { return dot({row[0], row[1], row[2]}, at) + row[3]; };
  return {along(rows[0]), along(rows[1]), along(rows[2])};
}

bool isVeiled(const Look& look) { return look.softEdge || look.opacity < 1; }

// O que não muda de um pedaço do modelo para outro: onde o objeto está e esteve.
struct Placement {
  Rows past{};
  std::uint32_t bones = 0, pastBones = 0;
};

// Guarda os ossos no quadro e devolve onde começam, contando de 1. Zero é nenhum.
std::uint32_t addBones(FrameInput& input, const std::vector<Rows>& bones) {
  if (bones.empty()) return 0;
  const auto first = static_cast<std::uint32_t>(input.bones.size() + 1);
  input.bones.insert(input.bones.end(), bones.begin(), bones.end());
  return first;
}

Placement placeLook(const Look& look, PastLooks before, FrameInput& input) {
  Placement placed{.past = look.rows};
  placed.bones = addBones(input, look.bones);
  placed.pastBones = placed.bones;
  if (before.looks == nullptr) return placed;
  const auto old = before.looks->find(look.id.slot);
  if (old == before.looks->end() || old->second.id != look.id ||
      jumped(old->second.at, look.at, before.carried) || mirrored(old->second, look))
    return placed;
  placed.past = old->second.rows;
  if (old->second.bones.size() == look.bones.size()) placed.pastBones = addBones(input, old->second.bones);
  return placed;
}

// As texturas de um terreno já na placa, com os limites de cada uma. Sem limite, tudo passa dele.
Result<GroundData> groundOf(const Ground& ground, Assets& assets, FrameInput& input) {
  constexpr Span always{.from = -2e6F, .to = -1e6F};
  GroundData out{.count = static_cast<std::uint32_t>(ground.layers.size()), .layers = {}};
  for (std::size_t i = 0; i < ground.paints.size(); ++i) {
    if (ground.paints.at(i).empty()) continue;
    const auto paint = assets.texture(ground.paints.at(i), Meaning::color);
    if (!paint) return std::unexpected(paint.error());
    out.paints.at(i) = paint->index;
  }
  for (std::size_t i = 0; i < ground.layers.size(); ++i) {
    const GroundLayer& layer = ground.layers[i];
    const auto image = assets.texture(layer.image, Meaning::color);
    if (!image) return std::unexpected(image.error());
    const auto relief = assets.texture(layer.relief, Meaning::relief);
    if (!relief) return std::unexpected(relief.error());
    out.layers.at(i) = {.image = image->index,
                        .relief = relief->index,
                        .scale = 1 / layer.scale,
                        .gloss = layer.gloss,
                        .slope = layer.slope.value_or(always),
                        .above = layer.above.value_or(always),
                        .paint = layer.paint};
    input.mirrors = input.mirrors || layer.gloss > 0;
    input.sharp = input.sharp || layer.gloss > sharpGloss;
  }
  return out;
}

// O acabamento de um pedaço: o do objeto, se ele tem um, ou o do modelo.
struct Coat {
  float gloss = 0, metal = 0;
  TextureId finish;
};
Result<Coat> coatOf(const Look& look, const LoadedPart& part, Assets& assets) {
  Coat out{.gloss = part.gloss, .metal = part.metal, .finish = part.finish};
  if (!look.finish.empty()) {
    const auto finish = assets.texture(look.finish, Meaning::finish);
    if (!finish) return std::unexpected(finish.error());
    // A imagem diz tudo, a não ser que os números também venham.
    out = {.gloss = 0, .metal = 1, .finish = *finish};
  }
  if (look.gloss >= 0) out.gloss = look.gloss;
  if (look.metal >= 0) out.metal = look.metal;
  return out;
}

// Os objetos de um mesmo modelo: um Batch para cada pedaço dele.
Result<void> addGroup(std::span<const Look* const> group, PastLooks before, Assets& assets, Customs& customs,
                      FrameInput& input) {
  const auto game = customs.object(group.front()->shader);
  if (!game) return std::unexpected(game.error());
  const auto model = assets.model(group.front()->model);
  if (!model) return std::unexpected(model.error());
  std::uint32_t ground = 0;
  if (const auto& own = (*model)->ground) {
    const auto data = groundOf(*own, assets, input);
    if (!data) return std::unexpected(data.error());
    input.grounds.push_back(*data);
    ground = static_cast<std::uint32_t>(input.grounds.size()) << groundShift;
  }
  const Curve curve = curveOf(input.frame);
  std::vector<Placement> places;
  places.reserve(group.size());
  for (const Look* look : group) places.push_back(placeLook(*look, before, input));
  for (std::size_t index = 0; index < (*model)->parts.size(); ++index) {
    const LoadedPart& part = (*model)->parts[index];
    const auto shows = [&](const Look* look) { return !look->part || *look->part == index; };
    const auto count = static_cast<std::uint32_t>(std::ranges::count_if(group, shows));
    if (count == 0) continue;
    input.batches.push_back({.model = group.front()->model,
                             .part = static_cast<std::uint32_t>(index),
                             .corners = part.corners,
                             .vertices = part.vertices,
                             .indices = part.indices,
                             .holds = part.holds,
                             .levels = part.levels,
                             .first = static_cast<std::uint32_t>(input.instances.size()),
                             .count = count,
                             .game = *game,
                             .veiled = isVeiled(*group.front())});
    for (std::size_t i = 0; i < group.size(); ++i) {
      const Look& look = *group[i];
      if (!shows(&look)) continue;
      if (part.holds && look.bones.empty()) {
        return std::unexpected(Error{std::format("{}: falta a pose deste modelo", look.model)});
      }
      const auto image = look.image.empty() ? part.image : assets.texture(look.image, Meaning::color);
      if (!image) return std::unexpected(image.error());
      const auto relief = look.relief.empty() ? part.relief : assets.texture(look.relief, Meaning::relief);
      if (!relief) return std::unexpected(relief.error());
      const auto extra =
          look.shaderImage.empty() ? TextureId{} : assets.texture(look.shaderImage, Meaning::color);
      if (!extra) return std::unexpected(extra.error());
      const auto coat = coatOf(look, part, assets);
      if (!coat) return std::unexpected(coat.error());
      const bool flat = look.part || look.model == "sprite" || look.model == "cloth";
      input.instances.push_back(
          {.rows = look.rows,
           .past = places[i].past,
           .tint = {look.tint.x * part.tint.x, look.tint.y * part.tint.y, look.tint.z * part.tint.z},
           .glow = look.glow,
           .image = image->index,
           .relief = relief->index,
           .opacity = look.opacity,
           .kind = (look.softEdge ? softEdge : 0) | (flat ? flatModel : 0) |
                   (look.stains && !part.holds ? stained : 0) | (part.repeats ? repeated : 0) |
                   (look.coarse ? coarse : 0) | (look.shadow ? 0 : shadeless) |
                   (image->whole ? unbroken : 0) | ground,
           .bones = part.holds ? places[i].bones : 0,
           .pastBones = part.holds ? places[i].pastBones : 0,
           .gloss = coat->gloss,
           .soft = part.soft,
           .metal = coat->metal,
           .finish = coat->finish.index,
           .extra = extra->index,
           .dials = look.dials,
           .dialTint = look.dialTint});
      input.mirrors = input.mirrors || coat->gloss > 0 || coat->metal > 0;
      input.sharp = input.sharp || coat->gloss > sharpGloss || coat->finish.index != 0 || *game != nullptr;
      const float largest =
          std::max({std::abs(look.scale.x), std::abs(look.scale.y), std::abs(look.scale.z)});
      float radius = part.radius * largest * (part.holds ? stretched : 1);
      if (*game != nullptr && (*game)->bends) radius = (radius * bentScale) + (*game)->bendReach;
      input.balls.push_back(curve.rounded(Ball{.at = placed(look.rows, part.center), .radius = radius}));
    }
  }
  return {};
}

}  // namespace

Result<void> addLooks(const Scene& scene, PastLooks before, Assets& assets, Customs& customs,
                      FrameInput& input) {
  std::vector<const Look*> order;
  order.reserve(scene.looks.size());
  for (const Look& look : scene.looks) order.push_back(&look);
  const auto key = [](const Look* look) {
    return std::tuple<bool, std::string_view, std::string_view>(isVeiled(*look), look->model, look->shader);
  };
  std::ranges::stable_sort(order, {}, key);
  for (std::size_t first = 0; first < order.size();) {
    std::size_t last = first + 1;
    while (last < order.size() && key(order[last]) == key(order[first])) ++last;
    const auto group = std::span<const Look* const>(order).subspan(first, last - first);
    if (auto done = addGroup(group, before, assets, customs, input); !done) return done;
    first = last;
  }
  return {};
}

}  // namespace adam
