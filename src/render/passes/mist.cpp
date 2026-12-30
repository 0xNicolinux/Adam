#include "render/mist.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "base/image.hpp"
#include "gpu/commands.hpp"
#include "gpu/graph.hpp"
#include "gpu/types.hpp"
#include "render/frame_data.hpp"
#include "render/passes/passes.hpp"

namespace adam {
namespace {

// Igual a Push em shaders/mists.slang.
struct Push {
  std::uint64_t frame;
  std::uint32_t source = 0, sunny = 0, beams = 0;
};

}  // namespace

GraphTexture addMistPasses(Graph& graph, const MistPipelines& pipelines, const FrameInput& input,
                           Extent inside, const SceneTextures& scene, const ShadowMaps& shadows,
                           std::optional<GraphTexture> grid, bool even) {
  constexpr Extent size{.width = mistColumns * mistAcross, .height = mistRows * mistDown};
  const std::array<GraphTexture, 2> pair = {graph.kept("neblina par", size, Format::hdr),
                                            graph.kept("neblina ímpar", size, Format::hdr)};
  const GraphTexture air = pair.at(even ? 0 : 1);
  const GraphTexture before = pair.at(even ? 1 : 0);
  const std::array<GraphTexture, 2> suns = {graph.kept("sol no ar, par", size, Format::motion),
                                            graph.kept("sol no ar, ímpar", size, Format::motion)};
  const GraphTexture sunny = suns.at(even ? 0 : 1);
  const GraphTexture sunnyBefore = suns.at(even ? 1 : 0);
  std::vector<GraphTexture> reads = {scene.depth, before, sunnyBefore, shadows.sun, shadows.lamps};
  if (grid) reads.push_back(*grid);
  const auto paint = [](Commands& commands, PipelineId pipeline, const Push& push) {
    commands.use(pipeline);
    commands.push(std::as_bytes(std::span(&push, 1)));
    commands.draw(3);
  };
  graph.pass({.name = "neblina",
              .colors = {{.texture = air, .clear = {}}, {.texture = sunny, .clear = {}}},
              .reads = std::move(reads),
              .draw = [=, &input](Commands& commands) {
                paint(commands, pipelines.air,
                      {.frame = uploadFrame(commands, input,
                                            {.sunShadow = shadows.sun,
                                             .lampShadow = shadows.lamps,
                                             .grid = grid,
                                             .mistBefore = before,
                                             .sunnyBefore = sunnyBefore}),
                       .source = commands.texture(scene.depth).index});
              }});
  const GraphTexture summed = graph.texture("neblina somada", size, Format::hdr);
  const GraphTexture calm = graph.texture("sol no ar, suave", size, Format::motion);
  const GraphTexture level = graph.texture("neblina suave", size, Format::hdr);
  graph.pass({.name = "neblina suave",
              .colors = {{.texture = level, .clear = {}}, {.texture = calm, .clear = {}}},
              .reads = {air, sunny},
              .draw = [=, &input](Commands& commands) {
                paint(commands, pipelines.calm,
                      {.frame = uploadFrame(commands, input, {}),
                       .source = commands.texture(air).index,
                       .sunny = commands.texture(sunny).index});
              }});
  graph.pass({.name = "neblina somada",
              .colors = {{.texture = summed, .clear = {}}},
              .reads = {level},
              .draw = [=, &input](Commands& commands) {
                paint(commands, pipelines.sum,
                      {.frame = uploadFrame(commands, input, {}), .source = commands.texture(level).index});
              }});
  std::optional<GraphTexture> beams;
  std::vector<GraphTexture> mixed = {scene.depth, summed};
  if (input.frame.sunLight[0] + input.frame.sunLight[1] + input.frame.sunLight[2] > 0) {
    beams = graph.texture("feixes", {.width = (inside.width + 1) / 2, .height = (inside.height + 1) / 2},
                          Format::hdr);
    mixed.push_back(*beams);
    graph.pass({.name = "feixes na neblina",
                .colors = {{.texture = *beams, .clear = {}}},
                .reads = {scene.depth, shadows.sun, calm},
                .draw = [=, &input](Commands& commands) {
                  paint(commands, pipelines.beams,
                        {.frame = uploadFrame(commands, input, {.sunShadow = shadows.sun}),
                         .source = commands.texture(scene.depth).index,
                         .sunny = commands.texture(calm).index});
                }});
  }
  graph.pass({.name = "neblina na cena",
              .colors = {{.texture = scene.light, .clear = {}}},
              .reads = std::move(mixed),
              .draw = [=, &input](Commands& commands) {
                paint(commands, pipelines.mix,
                      {.frame = uploadFrame(commands, input, {.mist = summed}),
                       .source = commands.texture(scene.depth).index,
                       .beams = beams ? commands.texture(*beams).index : 0});
              }});
  return summed;
}

}  // namespace adam
