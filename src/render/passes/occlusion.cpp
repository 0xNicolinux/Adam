#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "base/image.hpp"
#include "gpu/commands.hpp"
#include "gpu/graph.hpp"
#include "gpu/types.hpp"
#include "render/frame_data.hpp"
#include "render/passes/passes.hpp"
#include "render/scene.hpp"

namespace adam {

DepthTextures addDepth(Graph& graph, PipelineId pipeline, const FrameInput& input, Extent size) {
  const GraphTexture depth = graph.texture("profundidade", size, Format::depth);
  const GraphTexture normals = graph.texture("direções", size, Format::motion);
  graph.pass({.name = "profundidade",
              .colors = {{.texture = normals, .clear = std::array<float, 4>{}}},
              .depth = Target{.texture = depth, .clear = std::array<float, 4>{}},
              .draw = [&input, pipeline](Commands& commands) {
                const std::uint64_t frame = uploadFrame(commands, input, {});
                drawObjects(commands, {.common = pipeline, .own = &GamePipelines::depth}, input,
                            uploadObjects(commands, input), frame, input.seen);
              }});
  return {.depth = depth, .normals = normals};
}

GraphTexture addOcclusion(Graph& graph, const OcclusionPipelines& pipelines, const FrameInput& input,
                          const Shade& shade, const DepthTextures& depth, Extent size) {
  // Igual a Push em shaders/occlusion.slang.
  struct Push {
    std::uint64_t frame;
    std::uint32_t depth, normals, raw;
    float reach, contact, strength;
  };
  const auto add = [&](const char* name, PipelineId pipeline, const GraphTexture* raw) {
    const GraphTexture out = graph.texture(name, size, Format::pair);
    std::vector<GraphTexture> reads = {depth.depth, depth.normals};
    if (raw != nullptr) reads.push_back(*raw);
    graph.pass({.name = name,
                .colors = {{.texture = out, .clear = {}}},
                .reads = reads,
                .draw = [&input, pipeline, shade, reads](Commands& commands) {
                  const Push push{.frame = uploadFrame(commands, input, {}),
                                  .depth = commands.texture(reads[0]).index,
                                  .normals = commands.texture(reads[1]).index,
                                  .raw = reads.size() > 2 ? commands.texture(reads[2]).index : 0,
                                  .reach = shade.occlusionReach,
                                  .contact = shade.contact,
                                  .strength = shade.occlusion};
                  commands.use(pipeline);
                  commands.push(std::as_bytes(std::span(&push, 1)));
                  commands.draw(3);
                }});
    return out;
  };
  const GraphTexture raw = add("oclusão", pipelines.trace, nullptr);
  return add("oclusão suave", pipelines.calm, &raw);
}

}  // namespace adam
