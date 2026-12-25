#include <cstdint>
#include <optional>
#include <span>

#include "gpu/commands.hpp"
#include "gpu/graph.hpp"
#include "gpu/types.hpp"
#include "render/frame_data.hpp"
#include "render/passes/passes.hpp"

namespace adam {

void addSky(Graph& graph, PipelineId pipeline, const FrameInput& input, const SceneTextures& scene) {
  graph.pass({.name = "céu",
              .colors = {{.texture = scene.light, .clear = {}}, {.texture = scene.motion, .clear = {}}},
              .depth = Target{.texture = scene.depth, .clear = std::nullopt},
              .draw = [&input, pipeline](Commands& commands) {
                const std::uint64_t frame = uploadFrame(commands, input, {}, {});
                commands.use(pipeline);
                commands.push(std::as_bytes(std::span(&frame, 1)));
                commands.draw(3);
              }});
}

}  // namespace adam
