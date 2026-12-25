#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "base/image.hpp"
#include "estado/schema.hpp"
#include "gpu/commands.hpp"
#include "gpu/graph.hpp"
#include "gpu/types.hpp"
#include "render/frame_data.hpp"
#include "render/passes/passes.hpp"

namespace adam {

SceneTextures addSurfaces(Graph& graph, PipelineId pipeline, const FrameInput& input, Extent size,
                          GraphTexture atlas, std::optional<GraphTexture> waterShadow) {
  std::vector<GraphTexture> reads = {atlas};
  if (waterShadow) reads.push_back(*waterShadow);
  const GraphTexture light = graph.texture("luz", size, Format::hdr);
  const GraphTexture depth = graph.texture("profundidade", size, Format::depth);
  const GraphTexture motion = graph.texture("movimento", size, Format::motion);
  const Vec3 back = input.backdrop;
  graph.pass({.name = "superfícies",
              .colors = {{.texture = light, .clear = std::array<float, 4>{back.x, back.y, back.z, 0}},
                         {.texture = motion, .clear = std::array<float, 4>{}}},
              .depth = Target{.texture = depth, .clear = std::array<float, 4>{}},
              .reads = std::move(reads),
              .draw = [&input, pipeline, atlas, waterShadow](Commands& commands) {
                ScenePush push{.view = uploadFrame(commands, input, atlas, waterShadow)};
                const std::uint64_t instances = commands.upload(std::as_bytes(std::span(input.instances)));
                commands.use(pipeline);
                for (const Batch& batch : input.batches) {
                  push.instances = instances + (batch.first * sizeof(InstanceData));
                  push.vertices = commands.address(batch.vertices);
                  commands.push(std::as_bytes(std::span(&push, 1)));
                  commands.drawIndexed(batch.indices, batch.indexCount, batch.count);
                }
              }});
  return {.light = light, .depth = depth, .motion = motion};
}

}  // namespace adam
