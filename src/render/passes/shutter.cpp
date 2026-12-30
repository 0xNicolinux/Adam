#include <cstdint>
#include <span>

#include "base/image.hpp"
#include "gpu/commands.hpp"
#include "gpu/graph.hpp"
#include "gpu/types.hpp"
#include "render/frame_data.hpp"
#include "render/passes/passes.hpp"

namespace adam {
namespace {

// Igual a Push em shaders/shutter.slang.
struct Push {
  std::uint64_t frame = 0;
  std::uint32_t light = 0, motion = 0, depth = 0, blocks = 0;
  float open = 0, most = 0;
};

void paint(Commands& commands, PipelineId pipeline, const Push& push) {
  commands.use(pipeline);
  commands.push(std::as_bytes(std::span(&push, 1)));
  commands.draw(3);
}

}  // namespace

GraphTexture addShutter(Graph& graph, const ShutterPipelines& pipelines, const FrameInput& input, Extent size,
                        Extent inside, GraphTexture light, const SceneTextures& scene, float open) {
  // Blocos de 36 pontos, em duas etapas: o rastro mais longo cabe no bloco do lado.
  GraphTexture from = scene.motion;
  Extent side = inside;
  for (const char* const name : {"movimento, blocos menores", "movimento, blocos"}) {
    side = {.width = (side.width + 5) / 6, .height = (side.height + 5) / 6};
    const GraphTexture to = graph.texture(name, side, Format::motion);
    graph.pass({.name = "obturador, blocos",
                .colors = {{.texture = to, .clear = {}}},
                .reads = {from},
                .draw = [=](Commands& commands) {
                  paint(commands, pipelines.largest, {.motion = commands.texture(from).index});
                }});
    from = to;
  }
  const GraphTexture out = graph.texture("luz com o movimento", size, Format::hdr);
  graph.pass({.name = "obturador",
              .colors = {{.texture = out, .clear = {}}},
              .reads = {light, scene.motion, scene.depth, from},
              .draw = [=, &input](Commands& commands) {
                paint(commands, pipelines.blur,
                      {.frame = uploadFrame(commands, input, {}),
                       .light = commands.texture(light).index,
                       .motion = commands.texture(scene.motion).index,
                       .depth = commands.texture(scene.depth).index,
                       .blocks = commands.texture(from).index,
                       .open = open,
                       .most = static_cast<float>(size.height) / 30});
              }});
  return out;
}

}  // namespace adam
