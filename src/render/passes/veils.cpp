#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "base/image.hpp"
#include "gpu/commands.hpp"
#include "gpu/graph.hpp"
#include "gpu/types.hpp"
#include "render/frame_data.hpp"
#include "render/passes/passes.hpp"

namespace adam {
namespace {

using Group = std::span<const Veil>;

// Igual a Push em shaders/veils.slang.
struct Push {
  std::uint64_t frame = 0;
  std::uint32_t depth = 0, small = 0, light = 0, ahead = 0;
};

void cover(Commands& commands, PipelineId pipeline, const Push& push) {
  commands.use(pipeline);
  commands.push(std::as_bytes(std::span(&push, 1)));
  commands.draw(3);
}

// O que um grupo lê e onde ele é pintado.
struct Canvas {
  Target light, ahead;
  GraphTexture depth;  // do tamanho de light
};
struct Reads {
  ShadowMaps shadows;
  std::optional<GraphTexture> waterShadow, grid, mist;
};

void addGroup(Graph& graph, const VeilPipelines& pipelines, const FrameInput& input, std::uint32_t stage,
              Group group, const char* name, const Canvas& canvas, const Reads& from) {
  std::vector<GraphTexture> reads = {canvas.depth, from.shadows.sun, from.shadows.lamps};
  for (const auto& one : {from.waterShadow, from.grid, from.mist}) {
    if (one) reads.push_back(*one);
  }
  graph.pass({.name = name,
              .colors = {canvas.light, canvas.ahead},
              .reads = std::move(reads),
              .draw = [&input, stage, group, pipelines, depth = canvas.depth, from](Commands& commands) {
                // Igual a Push em shaders/particles.slang.
                struct Sparks {
                  std::uint64_t frame, emitter, view = 0;
                };
                const std::uint64_t frame = uploadFrame(commands, input,
                                                        {.sunShadow = from.shadows.sun,
                                                         .lampShadow = from.shadows.lamps,
                                                         .waterShadow = from.waterShadow,
                                                         .occlusion = {},
                                                         .depth = depth,
                                                         .grid = from.grid,
                                                         .mist = from.mist,
                                                         .rays = true});
                const ObjectData objects = uploadObjects(commands, input);
                const std::vector<std::uint64_t> emitters = uploadEmitters(commands, input);
                for (const Veil& veil : group) {
                  if (veil.stage != stage) continue;
                  if (veil.object) {
                    drawObjects(commands, {.common = pipelines.object, .own = &GamePipelines::veil}, input,
                                objects, frame, {*veil.object});
                    continue;
                  }
                  const Sparks push{.frame = frame, .emitter = emitters.at(veil.emitter)};
                  commands.use(pipelines.particles);
                  commands.push(std::as_bytes(std::span(&push, 1)));
                  commands.draw(veil.count * 6);
                }
              }});
}

}  // namespace

void addVeils(Graph& graph, const VeilPipelines& pipelines, const FrameInput& input, std::uint32_t stage,
              Extent size, SceneTextures& scene, const ShadowMaps& shadows,
              std::optional<GraphTexture> waterShadow, std::optional<GraphTexture> grid,
              std::optional<GraphTexture> mist) {
  const Reads from{.shadows = shadows, .waterShadow = waterShadow, .grid = grid, .mist = mist};
  const Extent half{.width = (size.width + 1) / 2, .height = (size.height + 1) / 2};
  std::optional<GraphTexture> small;  // a distância da cena, em metade do lado
  const auto ahead = [&]() -> Target {
    const bool first = !scene.veiled;
    if (first) scene.veiled = graph.texture("distância dos transparentes", size, Format::motion);
    return {.texture = *scene.veiled, .clear = first ? std::optional(std::array<float, 4>{}) : std::nullopt};
  };
  // Os vizinhos na fila que são do mesmo tipo vão juntos: a ordem do mais longe ao mais perto não muda.
  const Group all(input.veils);
  for (std::size_t i = 0; i < all.size();) {
    if (all[i].stage != stage) {
      ++i;
      continue;
    }
    std::size_t end = i + 1;
    while (end < all.size() && (all[end].stage != stage || all[end].coarse == all[i].coarse)) ++end;
    const Group group = all.subspan(i, end - i);
    const bool halved = all[i].coarse;
    i = end;
    if (!halved) {
      addGroup(graph, pipelines, input, stage, group, "transparentes",
               {.light = {.texture = scene.light, .clear = {}}, .ahead = ahead(), .depth = scene.depth},
               from);
      continue;
    }
    if (!small) {
      small = graph.texture("distância em metade do lado", half, Format::motion);
      graph.pass({.name = "volumes: distância",
                  .colors = {{.texture = *small, .clear = {}}},
                  .reads = {scene.depth},
                  .draw = [=, depth = scene.depth](Commands& commands) {
                    cover(commands, pipelines.shrink, {.depth = commands.texture(depth).index});
                  }});
    }
    constexpr std::array<float, 4> nothing{};
    const GraphTexture light = graph.texture("volumes", half, Format::hdr);
    const GraphTexture away = graph.texture("distância dos volumes", half, Format::motion);
    addGroup(graph, pipelines, input, stage, group, "volumes",
             {.light = {.texture = light, .clear = nothing},
              .ahead = {.texture = away, .clear = nothing},
              .depth = *small},
             from);
    graph.pass({.name = "volumes na cena",
                .colors = {{.texture = scene.light, .clear = {}}, ahead()},
                .reads = {scene.depth, *small, light, away},
                .draw = [=, &input, depth = scene.depth, tiny = *small](Commands& commands) {
                  cover(commands, pipelines.mix,
                        {.frame = uploadFrame(commands, input, {}),
                         .depth = commands.texture(depth).index,
                         .small = commands.texture(tiny).index,
                         .light = commands.texture(light).index,
                         .ahead = commands.texture(away).index});
                }});
  }
}

}  // namespace adam
