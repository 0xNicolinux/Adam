#include <cstdint>
#include <span>
#include <tuple>

#include "base/image.hpp"
#include "gpu/commands.hpp"
#include "gpu/graph.hpp"
#include "gpu/types.hpp"
#include "render/frame_data.hpp"
#include "render/passes/passes.hpp"

namespace adam {
namespace {

// Iguais em shaders/clouds.slang: 96 fatias com uma beirada, dez por fileira.
constexpr std::uint32_t volumeSide = (96 + 2) * 10;
constexpr std::uint32_t weatherSide = 512;

// Igual a Push em shaders/clouds.slang.
struct Push {
  std::uint64_t frame = 0;
  std::uint32_t depth = 0, volume = 0, weather = 0, clouds = 0, away = 0;
};

void paint(Commands& commands, PipelineId pipeline, const Push& push) {
  commands.use(pipeline);
  commands.push(std::as_bytes(std::span(&push, 1)));
  commands.draw(3);
}

}  // namespace

CloudNoise addCloudNoise(Graph& graph, const CloudPipelines& pipelines, bool fresh) {
  const GraphTexture volume =
      graph.kept("tufos das nuvens", {.width = volumeSide, .height = volumeSide}, Format::color);
  const GraphTexture weather =
      graph.kept("onde há nuvem", {.width = weatherSide, .height = weatherSide}, Format::color);
  if (fresh) {
    for (const auto& [name, to, pipeline] : {std::tuple{"tufos das nuvens", volume, pipelines.volume},
                                             {"onde há nuvem", weather, pipelines.weather}}) {
      graph.pass({.name = name,
                  .colors = {{.texture = to, .clear = {}}},
                  .draw = [pipeline](Commands& commands) { paint(commands, pipeline, {}); }});
    }
  }
  return {.volume = volume, .weather = weather};
}

void addClouds(Graph& graph, const CloudPipelines& pipelines, const FrameInput& input, Extent inside,
               const SceneTextures& scene, const CloudNoise& noise) {
  const auto [volume, weather] = noise;
  const Extent half{.width = (inside.width + 1) / 2, .height = (inside.height + 1) / 2};
  const GraphTexture light = graph.texture("nuvens", half, Format::hdr);
  const GraphTexture away = graph.texture("distância das nuvens", half, Format::motion);
  graph.pass({.name = "nuvens",
              .colors = {{.texture = light, .clear = {}}, {.texture = away, .clear = {}}},
              .reads = {scene.depth, volume, weather},
              .draw = [=, &input](Commands& commands) {
                paint(commands, pipelines.march,
                      {.frame = uploadFrame(commands, input, {}),
                       .depth = commands.texture(scene.depth).index,
                       .volume = commands.texture(volume).index,
                       .weather = commands.texture(weather).index});
              }});
  graph.pass({.name = "nuvens na cena",
              .colors = {{.texture = scene.light, .clear = {}}, {.texture = scene.motion, .clear = {}}},
              .reads = {scene.depth, light, away, volume, weather},
              .draw = [=, &input](Commands& commands) {
                paint(commands, pipelines.mix,
                      {.frame = uploadFrame(commands, input, {}),
                       .depth = commands.texture(scene.depth).index,
                       .volume = commands.texture(volume).index,
                       .weather = commands.texture(weather).index,
                       .clouds = commands.texture(light).index,
                       .away = commands.texture(away).index});
              }});
}

void addShafts(Graph& graph, PipelineId pipeline, const FrameInput& input, const SceneTextures& scene) {
  graph.pass(
      {.name = "raios de sol",
       .colors = {{.texture = scene.light, .clear = {}}},
       .reads = {scene.depth},
       .draw = [=, &input](Commands& commands) {
         paint(commands, pipeline,
               {.frame = uploadFrame(commands, input, {}), .depth = commands.texture(scene.depth).index});
       }});
}

}  // namespace adam
