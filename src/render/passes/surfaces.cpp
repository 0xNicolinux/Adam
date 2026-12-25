#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "base/image.hpp"
#include "estado/schema.hpp"
#include "gpu/commands.hpp"
#include "gpu/graph.hpp"
#include "gpu/types.hpp"
#include "render/frame_data.hpp"
#include "render/passes/passes.hpp"

namespace adam {

GraphTexture addSurfaces(Graph& graph, PipelineId pipeline, const FrameInput& input, Extent size,
                         GraphTexture atlas) {
  const GraphTexture light = graph.texture("luz", size, Format::hdr);
  const GraphTexture depth = graph.texture("profundidade", size, Format::depth);
  const Vec3 back = input.backdrop;
  graph.pass({.name = "superfícies",
              .color = Target{.texture = light, .clear = std::array<float, 4>{back.x, back.y, back.z, 1}},
              .depth = Target{.texture = depth, .clear = std::array<float, 4>{}},
              .reads = {atlas},
              .draw = [&input, pipeline, atlas](Commands& commands) {
                std::vector<ShadowViewData> views;
                views.reserve(input.views.size());
                for (const ShadowView& view : input.views) views.push_back(view.data);
                FrameData frame = input.frame;
                frame.views = commands.upload(std::as_bytes(std::span(views)));
                frame.lamps = commands.upload(std::as_bytes(std::span(input.lamps)));
                frame.lampCount = static_cast<std::uint32_t>(input.lamps.size());
                frame.atlas = commands.texture(atlas).index;
                ScenePush push{.view = commands.upload(std::as_bytes(std::span(&frame, 1)))};
                const std::uint64_t instances = commands.upload(std::as_bytes(std::span(input.instances)));
                commands.use(pipeline);
                for (const Batch& batch : input.batches) {
                  push.instances = instances + (batch.first * sizeof(InstanceData));
                  push.vertices = commands.address(batch.vertices);
                  commands.push(std::as_bytes(std::span(&push, 1)));
                  commands.drawIndexed(batch.indices, batch.indexCount, batch.count);
                }
              }});
  return light;
}

}  // namespace adam
