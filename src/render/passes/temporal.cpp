#include <array>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

#include "gpu/commands.hpp"
#include "gpu/graph.hpp"
#include "gpu/types.hpp"
#include "render/frame_data.hpp"
#include "render/passes/passes.hpp"

namespace adam {

void addTemporal(Graph& graph, PipelineId pipeline, const FrameInput& input, const SceneTextures& scene,
                 const History& history) {
  // Igual a Push em shaders/temporal.slang.
  struct Push {
    std::uint64_t frame;
    std::uint32_t light, depth, motion, veiled, pastAhead, past;
    std::array<float, 2> jitter;
    std::uint32_t fresh;
  };
  std::vector<GraphTexture> reads = {scene.light, scene.depth, scene.motion, history.past, history.pastAhead};
  if (scene.veiled) reads.push_back(*scene.veiled);
  graph.pass({.name = "antisserrilhado",
              .colors = {{.texture = history.kept, .clear = {}}, {.texture = history.keptAhead, .clear = {}}},
              .reads = std::move(reads),
              .draw = [=, &input](Commands& commands) {
                const Push push{.frame = uploadFrame(commands, input, {}),
                                .light = commands.texture(scene.light).index,
                                .depth = commands.texture(scene.depth).index,
                                .motion = commands.texture(scene.motion).index,
                                .veiled = scene.veiled ? commands.texture(*scene.veiled).index : 0,
                                .pastAhead = commands.texture(history.pastAhead).index,
                                .past = commands.texture(history.past).index,
                                .jitter = history.jitter,
                                .fresh = history.fresh ? 1U : 0U};
                commands.use(pipeline);
                commands.push(std::as_bytes(std::span(&push, 1)));
                commands.draw(3);
              }});
}

}  // namespace adam
