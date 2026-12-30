#include <cstdint>
#include <span>

#include "base/image.hpp"
#include "estado/schema.hpp"
#include "gpu/commands.hpp"
#include "gpu/graph.hpp"
#include "gpu/types.hpp"
#include "render/frame_data.hpp"
#include "render/passes/passes.hpp"
#include "render/scene.hpp"

namespace adam {

GraphTexture addScreen(Graph& graph, PipelineId pipeline, const FrameInput& input, Extent size,
                       GraphTexture image, GraphTexture depth, const ScreenLook& look) {
  // Igual a Push em shaders/screens.slang.
  struct Push {
    std::uint64_t frame;
    std::uint32_t image, depth;
    Vec3 dials, tint;
  };
  const GraphTexture out = graph.texture("imagem do jogo", size, Format::color);
  graph.pass(
      {.name = "shader da tela",
       .colors = {{.texture = out, .clear = {}}},
       .reads = {image, depth},
       .draw = [&input, pipeline, image, depth, dials = look.dials, tint = look.tint](Commands& commands) {
         const Push push{.frame = uploadFrame(commands, input, {}),
                         .image = commands.texture(image).index,
                         .depth = commands.texture(depth).index,
                         .dials = dials,
                         .tint = tint};
         commands.use(pipeline);
         commands.push(std::as_bytes(std::span(&push, 1)));
         commands.draw(3);
       }});
  return out;
}

}  // namespace adam
