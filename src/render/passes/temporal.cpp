#include <array>
#include <cstdint>
#include <span>

#include "gpu/commands.hpp"
#include "gpu/graph.hpp"
#include "gpu/types.hpp"
#include "render/passes/passes.hpp"

namespace adam {

void addTemporal(Graph& graph, PipelineId pipeline, const SceneTextures& scene, const History& history) {
  // Igual a Push em shaders/temporal.slang.
  struct Push {
    std::uint32_t light, depth, motion, past;
    std::array<float, 2> jitter;
    std::uint32_t fresh;
  };
  graph.pass({.name = "antisserrilhado",
              .colors = {{.texture = history.kept, .clear = {}}},
              .reads = {scene.light, scene.depth, scene.motion, history.past},
              .draw = [=](Commands& commands) {
                const Push push{.light = commands.texture(scene.light).index,
                                .depth = commands.texture(scene.depth).index,
                                .motion = commands.texture(scene.motion).index,
                                .past = commands.texture(history.past).index,
                                .jitter = history.jitter,
                                .fresh = history.fresh ? 1U : 0U};
                commands.use(pipeline);
                commands.push(std::as_bytes(std::span(&push, 1)));
                commands.draw(3);
              }});
}

}  // namespace adam
