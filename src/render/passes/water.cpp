#include <array>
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
#include "render/lights.hpp"
#include "render/passes/passes.hpp"

namespace adam {
namespace {

// Igual a Push em shaders/water.slang.
struct Push {
  std::uint64_t frame = 0;
  std::uint32_t light = 0, depth = 0, motion = 0, waves = 0, veiled = 0, nearest = 0, part = 0;
};

constexpr std::uint32_t drops = 90'000;

// Cada onda é uma cópia da malha.
std::uint32_t waveCount(const FrameInput& input) {
  return input.water ? static_cast<std::uint32_t>(input.water->waves.size()) : 0;
}

}  // namespace

GraphTexture addWaterShadow(Graph& graph, PipelineId pipeline, const FrameInput& input) {
  const GraphTexture shadow = graph.texture(
      "água vista pelo sol", {.width = waterShadowSize, .height = waterShadowSize}, Format::depth);
  graph.pass({.name = "sombra da água",
              .depth = Target{.texture = shadow, .clear = std::array<float, 4>{}},
              .draw = [&input, pipeline](Commands& commands) {
                if (!input.water) return;
                const Push push{.frame = uploadFrame(commands, input, {})};
                commands.use(pipeline);
                commands.push(std::as_bytes(std::span(&push, 1)));
                commands.drawIndexed(input.water->buffers.indices, 0, input.water->buffers.indexCount,
                                     waveCount(input));
              }});
  return shadow;
}

namespace {

struct WaterTargets {
  GraphTexture light, depth;
};

// O lábio que passa entre a câmera e o que ela olha, por cima da água já pronta.
void addFading(Graph& graph, const WaterPipelines& pipelines, const FrameInput& input, Extent size,
               const SceneTextures& scene, const ShadowMaps& shadows, GraphTexture waterShadow,
               std::optional<GraphTexture> grid, WaterTargets to) {
  if (!input.water) return;
  const GraphTexture nearest = graph.texture("o lábio mais perto", size, Format::depth);
  graph.pass({.name = "frente do lábio",
              .depth = Target{.texture = nearest, .clear = std::array<float, 4>{}},
              .reads = {to.depth},
              .draw = [&input, pipelines, to](Commands& commands) {
                const Push push{.frame = uploadFrame(commands, input, {}),
                                .depth = commands.texture(to.depth).index};
                commands.use(pipelines.nearest);
                commands.push(std::as_bytes(std::span(&push, 1)));
                commands.drawIndexed(input.water->buffers.indices, 0, input.water->buffers.indexCount,
                                     waveCount(input));
              }});
  std::vector<GraphTexture> reads = {scene.light,   scene.depth, scene.motion, shadows.sun,
                                     shadows.lamps, waterShadow, nearest};
  if (grid) reads.push_back(*grid);
  if (scene.veiled) reads.push_back(*scene.veiled);
  graph.pass({.name = "lábio que se desfaz",
              .colors = {{.texture = to.light, .clear = {}}},
              .depth = Target{.texture = to.depth, .clear = {}},
              .reads = std::move(reads),
              .draw = [&input, pipelines, scene, shadows, waterShadow, grid, nearest](Commands& commands) {
                const FrameTextures textures{.sunShadow = shadows.sun,
                                             .lampShadow = shadows.lamps,
                                             .waterShadow = waterShadow,
                                             .grid = grid,
                                             .rays = true};
                Push push{.frame = uploadFrame(commands, input, textures),
                          .light = commands.texture(scene.light).index,
                          .depth = commands.texture(scene.depth).index,
                          .motion = commands.texture(scene.motion).index,
                          .waves = waveCount(input),
                          .veiled = scene.veiled ? commands.texture(*scene.veiled).index : 0,
                          .nearest = commands.texture(nearest).index};
                commands.use(pipelines.fading);
                for (push.part = 0; push.part < 3; ++push.part) {
                  commands.push(std::as_bytes(std::span(&push, 1)));
                  commands.drawIndexed(input.water->buffers.indices, 0, input.water->buffers.indexCount,
                                       waveCount(input));
                }
              }});
}

}  // namespace

SceneTextures addWater(Graph& graph, const WaterPipelines& pipelines, const FrameInput& input, Extent size,
                       const SceneTextures& scene, const ShadowMaps& shadows, GraphTexture waterShadow,
                       std::optional<GraphTexture> grid) {
  std::vector<GraphTexture> reads = {scene.light, scene.depth,   scene.motion,
                                     shadows.sun, shadows.lamps, waterShadow};
  if (grid) reads.push_back(*grid);
  if (scene.veiled) reads.push_back(*scene.veiled);
  const GraphTexture light = graph.texture("luz com água", size, Format::hdr);
  const GraphTexture depth = graph.texture("profundidade com água", size, Format::depth);
  const GraphTexture motion = graph.texture("movimento com água", size, Format::motion);
  graph.pass({.name = "água",
              .colors = {{.texture = light, .clear = std::array<float, 4>{}},
                         {.texture = motion, .clear = std::array<float, 4>{}}},
              .depth = Target{.texture = depth, .clear = std::array<float, 4>{}},
              .reads = reads,
              .draw = [&input, pipelines, scene, shadows, waterShadow, grid](Commands& commands) {
                if (!input.water) return;
                const FrameTextures textures{.sunShadow = shadows.sun,
                                             .lampShadow = shadows.lamps,
                                             .waterShadow = waterShadow,
                                             .grid = grid,
                                             .rays = true};
                const Push push{.frame = uploadFrame(commands, input, textures),
                                .light = commands.texture(scene.light).index,
                                .depth = commands.texture(scene.depth).index,
                                .motion = commands.texture(scene.motion).index,
                                .waves = waveCount(input),
                                .veiled = scene.veiled ? commands.texture(*scene.veiled).index : 0};
                commands.use(pipelines.under);
                commands.push(std::as_bytes(std::span(&push, 1)));
                commands.draw(3);
                commands.use(pipelines.water);
                commands.drawIndexed(input.water->buffers.indices, 0, input.water->buffers.indexCount,
                                     waveCount(input));
              }});
  if (input.frame.barred > 0)
    addFading(graph, pipelines, input, size, scene, shadows, waterShadow, grid, {light, depth});
  // Lê a distância da água para a névoa sumir aos poucos onde a encontra.
  graph.pass({.name = "borrifo",
              .colors = {{.texture = light, .clear = {}}},
              .reads = {depth, shadows.sun, shadows.lamps, waterShadow},
              .draw = [&input, pipelines, shadows, waterShadow, depth](Commands& commands) {
                if (!input.water) return;
                const Push push{.frame = uploadFrame(commands, input,
                                                     {.sunShadow = shadows.sun,
                                                      .lampShadow = shadows.lamps,
                                                      .waterShadow = waterShadow,
                                                      .occlusion = {},
                                                      .depth = depth})};
                commands.use(pipelines.spray);
                commands.push(std::as_bytes(std::span(&push, 1)));
                commands.draw(drops * 6, waveCount(input));
              }});
  return {.light = light, .depth = depth, .motion = motion};
}

}  // namespace adam
