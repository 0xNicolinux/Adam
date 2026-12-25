#include <array>
#include <cstdint>
#include <optional>
#include <span>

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
  std::uint32_t light = 0, depth = 0, motion = 0, unused = 0;
};

constexpr std::uint32_t drops = 90'000;

}  // namespace

GraphTexture addWaterShadow(Graph& graph, PipelineId pipeline, const FrameInput& input) {
  const GraphTexture shadow = graph.texture(
      "água vista pelo sol", {.width = waterShadowSize, .height = waterShadowSize}, Format::depth);
  graph.pass({.name = "sombra da água",
              .depth = Target{.texture = shadow, .clear = std::array<float, 4>{}},
              .draw = [&input, pipeline](Commands& commands) {
                if (!input.water) return;
                const Push push{.frame = uploadFrame(commands, input, {}, {})};
                commands.use(pipeline);
                commands.push(std::as_bytes(std::span(&push, 1)));
                commands.drawIndexed(input.water->buffers.indices, input.water->buffers.indexCount, 1);
              }});
  return shadow;
}

SceneTextures addWater(Graph& graph, const WaterPipelines& pipelines, const FrameInput& input, Extent size,
                       const SceneTextures& scene, GraphTexture atlas, GraphTexture shadow) {
  const GraphTexture light = graph.texture("luz com água", size, Format::hdr);
  const GraphTexture depth = graph.texture("profundidade com água", size, Format::depth);
  const GraphTexture motion = graph.texture("movimento com água", size, Format::motion);
  graph.pass({.name = "água",
              .colors = {{.texture = light, .clear = std::array<float, 4>{}},
                         {.texture = motion, .clear = std::array<float, 4>{}}},
              .depth = Target{.texture = depth, .clear = std::array<float, 4>{}},
              .reads = {scene.light, scene.depth, scene.motion, atlas, shadow},
              .draw = [&input, pipelines, scene, atlas, shadow](Commands& commands) {
                if (!input.water) return;
                const Push push{.frame = uploadFrame(commands, input, atlas, shadow),
                                .light = commands.texture(scene.light).index,
                                .depth = commands.texture(scene.depth).index,
                                .motion = commands.texture(scene.motion).index};
                commands.use(pipelines.under);
                commands.push(std::as_bytes(std::span(&push, 1)));
                commands.draw(3);
                commands.use(pipelines.water);
                commands.drawIndexed(input.water->buffers.indices, input.water->buffers.indexCount, 1);
                commands.use(pipelines.spray);
                commands.draw(drops * 6);
              }});
  return {.light = light, .depth = depth, .motion = motion};
}

}  // namespace adam
