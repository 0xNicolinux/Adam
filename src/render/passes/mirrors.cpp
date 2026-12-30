#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "base/image.hpp"
#include "gpu/commands.hpp"
#include "gpu/graph.hpp"
#include "gpu/types.hpp"
#include "render/frame_data.hpp"
#include "render/passes/passes.hpp"

namespace adam {

GraphTexture addMirrors(Graph& graph, const MirrorPipelines& pipelines, const FrameInput& input,
                        const SceneTextures& scene, const SurfaceReads& from, Extent size) {
  // Igual a Push em shaders/mirrors.slang.
  struct Push {
    std::uint64_t frame;
    std::uint32_t depth, normals, coat, light = 0, raw = 0;
  };
  const GraphTexture raw = graph.texture("reflexos", size, Format::hdr);
  std::vector<GraphTexture> reads = {scene.depth, scene.normals,    scene.coat,
                                     scene.light, from.shadows.sun, from.shadows.lamps};
  for (const auto& texture : {from.grid, from.bounce, from.waterShadow}) {
    if (texture) reads.push_back(*texture);
  }
  graph.pass({.name = "reflexos",
              .colors = {{.texture = raw, .clear = std::array<float, 4>{}}},
              .reads = reads,
              .draw = [=, &input](Commands& commands) {
                const Push push{.frame = uploadFrame(commands, input,
                                                     {.sunShadow = from.shadows.sun,
                                                      .lampShadow = from.shadows.lamps,
                                                      .waterShadow = from.waterShadow,
                                                      .grid = from.grid,
                                                      .bounce = from.bounce,
                                                      .rays = true}),
                                .depth = commands.texture(scene.depth).index,
                                .normals = commands.texture(scene.normals).index,
                                .coat = commands.texture(scene.coat).index,
                                .light = commands.texture(scene.light).index};
                commands.use(pipelines.trace);
                commands.push(std::as_bytes(std::span(&push, 1)));
                commands.draw(3);
              }});
  graph.pass({.name = "reflexos somados",
              .colors = {{.texture = scene.light, .clear = {}}},
              .reads = {scene.depth, scene.normals, scene.coat, raw},
              .draw = [=, &input](Commands& commands) {
                const Push push{.frame = uploadFrame(commands, input, {}),
                                .depth = commands.texture(scene.depth).index,
                                .normals = commands.texture(scene.normals).index,
                                .coat = commands.texture(scene.coat).index,
                                .raw = commands.texture(raw).index};
                commands.use(pipelines.sum);
                commands.push(std::as_bytes(std::span(&push, 1)));
                commands.draw(3);
              }});
  return raw;
}

}  // namespace adam
