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
#include "render/passes/passes.hpp"

namespace adam {
namespace {

// Com ondas mais compridas que isto, em metros, a água reflete o que a tela mostra, e os raios só até poucos
// metros. Igual em shaders/pools.slang.
constexpr float openWater = 8;

}  // namespace

SceneTextures addPools(Graph& graph, const PoolPipelines& pipelines, const FrameInput& input,
                       std::uint32_t layer, Extent size, const SceneTextures& scene,
                       const ShadowMaps& shadows, std::optional<GraphTexture> grid,
                       std::optional<GraphTexture> weather) {
  // Igual a Push em shaders/pools.slang.
  struct Push {
    std::uint64_t frame = 0, pool = 0;
    std::uint32_t light = 0, depth = 0, motion = 0, normals = 0, veiled = 0, weather = 0;
  };
  const GraphTexture light = graph.texture("luz com piscina", size, Format::hdr);
  const GraphTexture depth = graph.texture("profundidade com piscina", size, Format::depth);
  const GraphTexture motion = graph.texture("movimento com piscina", size, Format::motion);
  std::vector<GraphTexture> reads = {scene.light,   scene.depth, scene.motion,
                                     scene.normals, shadows.sun, shadows.lamps};
  if (grid) reads.push_back(*grid);
  if (scene.veiled) reads.push_back(*scene.veiled);
  if (weather) reads.push_back(*weather);
  graph.pass({.name = "água parada",
              .colors = {{.texture = light, .clear = std::array<float, 4>{}},
                         {.texture = motion, .clear = std::array<float, 4>{}}},
              .depth = Target{.texture = depth, .clear = std::array<float, 4>{}},
              .reads = std::move(reads),
              .draw = [=, &input](Commands& commands) {
                Push push{
                    .frame = uploadFrame(
                        commands, input,
                        {.sunShadow = shadows.sun, .lampShadow = shadows.lamps, .grid = grid, .rays = true}),
                    .light = commands.texture(scene.light).index,
                    .depth = commands.texture(scene.depth).index,
                    .motion = commands.texture(scene.motion).index,
                    .normals = commands.texture(scene.normals).index,
                    .veiled = scene.veiled ? commands.texture(*scene.veiled).index : 0,
                    .weather = weather ? commands.texture(*weather).index : 0};
                commands.use(pipelines.copy);
                commands.push(std::as_bytes(std::span(&push, 1)));
                commands.draw(3);
                for (const PoolInput& pool : input.pools) {
                  if (pool.layer != layer) continue;
                  PoolData data = pool.data;
                  commands.use(data.waveSize > openWater ? pipelines.open : pipelines.pool);
                  data.rings = commands.upload(std::as_bytes(std::span(pool.rings)));
                  push.pool = commands.upload(std::as_bytes(std::span(&data, 1)));
                  commands.push(std::as_bytes(std::span(&push, 1)));
                  commands.draw(36);
                }
              }});
  return {.light = light, .depth = depth, .motion = motion, .normals = scene.normals, .coat = scene.coat};
}

}  // namespace adam
