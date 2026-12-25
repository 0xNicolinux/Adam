#include <array>
#include <cstdint>
#include <span>

#include "gpu/commands.hpp"
#include "gpu/graph.hpp"
#include "gpu/types.hpp"
#include "render/frame_data.hpp"
#include "render/lights.hpp"
#include "render/passes/passes.hpp"

namespace adam {

GraphTexture addShadows(Graph& graph, PipelineId pipeline, const FrameInput& input) {
  const GraphTexture atlas =
      graph.texture("sombras", {.width = atlasSize, .height = atlasSize}, Format::depth);
  graph.pass({.name = "sombras",
              .depth = Target{.texture = atlas, .clear = std::array<float, 4>{}},
              .draw = [&input, pipeline](Commands& commands) {
                commands.use(pipeline);
                const std::uint64_t instances = commands.upload(std::as_bytes(std::span(input.instances)));
                for (const ShadowView& view : input.views) {
                  commands.area(view.tile);
                  ScenePush push{.view = commands.upload(std::as_bytes(std::span(&view.data, 1)))};
                  for (const Batch& batch : input.batches) {
                    push.instances = instances + (batch.first * sizeof(InstanceData));
                    push.vertices = commands.address(batch.vertices);
                    commands.push(std::as_bytes(std::span(&push, 1)));
                    commands.drawIndexed(batch.indices, batch.indexCount, batch.count);
                  }
                }
              }});
  return atlas;
}

}  // namespace adam
