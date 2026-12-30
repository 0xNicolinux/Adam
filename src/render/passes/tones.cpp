#include <cstdint>
#include <span>
#include <vector>

#include "base/image.hpp"
#include "estado/schema.hpp"
#include "gpu/commands.hpp"
#include "gpu/graph.hpp"
#include "gpu/types.hpp"
#include "render/passes/passes.hpp"
#include "render/scene.hpp"

namespace adam {
namespace {

// Igual a Push em shaders/tones.slang.
struct Push {
  std::uint32_t source = 0;
  ToneMode mode = ToneMode::final;
  float exposure = 1;
  std::uint32_t bloom = 0;
  float bloomed = 0;
  std::uint32_t mean = 0;
  float adapted = 0, contrast = 1, saturation = 1, warmth = 0, vignette = 0, crisping = 0;
  Vec3 shadows{1, 1, 1};
  float grain = 0;
  Vec3 lights{1, 1, 1};
  float time = 0;
};

}  // namespace

GraphTexture addTones(Graph& graph, PipelineId pipeline, Extent size, GraphTexture source,
                      const Finish& finish) {
  const GraphTexture out = graph.texture("imagem", size, Format::color);
  std::vector<GraphTexture> reads = {source};
  if (finish.bloom) reads.push_back(*finish.bloom);
  if (finish.mean) reads.push_back(*finish.mean);
  graph.pass({.name = "cores",
              .colors = {{.texture = out, .clear = {}}},
              .reads = reads,
              .draw = [=](Commands& commands) {
                const Grade& grade = finish.grade;
                const Push push{.source = commands.texture(source).index,
                                .mode = finish.mode,
                                .exposure = finish.exposure,
                                .bloom = finish.bloom ? commands.texture(*finish.bloom).index : 0,
                                .bloomed = finish.bloom ? grade.bloom : 0,
                                .mean = finish.mean ? commands.texture(*finish.mean).index : 0,
                                .adapted = finish.mean ? grade.adaptation : 0,
                                .contrast = grade.contrast,
                                .saturation = grade.saturation,
                                .warmth = grade.warmth,
                                .vignette = grade.vignette,
                                .crisping = finish.crisping,
                                .shadows = grade.shadows,
                                .grain = grade.grain,
                                .lights = grade.lights,
                                .time = finish.time};
                commands.use(pipeline);
                commands.push(std::as_bytes(std::span(&push, 1)));
                commands.draw(3);
              }});
  return out;
}

GraphTexture addEnlarged(Graph& graph, PipelineId pipeline, Extent size, GraphTexture source,
                         std::uint32_t times) {
  const GraphTexture out = graph.texture("imagem ampliada", size, Format::color);
  graph.pass({.name = "ampliação",
              .colors = {{.texture = out, .clear = {}}},
              .reads = {source},
              .draw = [=](Commands& commands) {
                const Push push{.source = commands.texture(source).index,
                                .mode = ToneMode::enlarged,
                                .exposure = static_cast<float>(times)};
                commands.use(pipeline);
                commands.push(std::as_bytes(std::span(&push, 1)));
                commands.draw(3);
              }});
  return out;
}

}  // namespace adam
