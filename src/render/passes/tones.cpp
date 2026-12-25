#include <cstdint>
#include <span>

#include "base/image.hpp"
#include "gpu/commands.hpp"
#include "gpu/graph.hpp"
#include "gpu/types.hpp"
#include "render/passes/passes.hpp"

namespace adam {

GraphTexture addTones(Graph& graph, PipelineId pipeline, Extent size, GraphTexture source, ToneMode mode,
                      float exposure, float crisping) {
  // Igual a Push em shaders/tones.slang.
  struct Push {
    std::uint32_t source;
    ToneMode mode;
    float exposure, crisping;
  };
  const GraphTexture out = graph.texture("imagem", size, Format::color);
  graph.pass({.name = "cores",
              .colors = {{.texture = out, .clear = {}}},
              .reads = {source},
              .draw = [=](Commands& commands) {
                const Push push{.source = commands.texture(source).index,
                                .mode = mode,
                                .exposure = exposure,
                                .crisping = crisping};
                commands.use(pipeline);
                commands.push(std::as_bytes(std::span(&push, 1)));
                commands.draw(3);
              }});
  return out;
}

}  // namespace adam
