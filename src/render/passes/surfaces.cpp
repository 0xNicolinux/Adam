#include <array>
#include <cstdint>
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
                          const SurfaceReads& from) {
  std::vector<GraphTexture> reads = {from.shadows.sun, from.shadows.lamps};
  if (from.waterShadow) reads.push_back(*from.waterShadow);
  if (from.occlusion) reads.push_back(*from.occlusion);
  if (from.bounce) reads.push_back(*from.bounce);
  if (from.grid) reads.push_back(*from.grid);
  const GraphTexture light = graph.texture("luz", size, Format::hdr);
  const GraphTexture motion = graph.texture("movimento", size, Format::motion);
  const GraphTexture normals = graph.texture("relevo", size, Format::motion);
  const GraphTexture coat = graph.texture("acabamento", size, Format::color);
  const Vec3 back = input.backdrop;
  graph.pass({.name = "superfícies",
              .colors = {{.texture = light, .clear = std::array<float, 4>{back.x, back.y, back.z, 0}},
                         {.texture = motion, .clear = std::array<float, 4>{}},
                         {.texture = normals, .clear = std::array<float, 4>{}},
                         {.texture = coat, .clear = std::array<float, 4>{}}},
              .depth = Target{.texture = from.depth, .clear = {}},
              .reads = std::move(reads),
              .draw = [&input, pipeline, from](Commands& commands) {
                const FrameTextures textures{.sunShadow = from.shadows.sun,
                                             .lampShadow = from.shadows.lamps,
                                             .waterShadow = from.waterShadow,
                                             .occlusion = from.occlusion,
                                             .grid = from.grid,
                                             .bounce = from.bounce};
                const std::uint64_t frame = uploadFrame(commands, input, textures);
                drawObjects(commands, {.common = pipeline, .own = &GamePipelines::surfaces}, input,
                            uploadObjects(commands, input), frame, input.seen);
              }});
  return {.light = light, .depth = from.depth, .motion = motion, .normals = normals, .coat = coat};
}

}  // namespace adam
