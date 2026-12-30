#include <array>
#include <cstddef>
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
#include "render/scene.hpp"

namespace adam {

namespace {

// O que as etapas do desfoque leem. Cada uma usa o que precisa.
struct Reads {
  std::optional<GraphTexture> light, depth, veiled, ahead, reach;
  std::vector<GraphTexture> lighter = {};
};

struct Step {
  const char* name;
  PipelineId pipeline;
  GraphTexture to;
};

void add(Graph& graph, const FrameInput& input, const Lens& lens, Step step, Reads reads) {
  std::vector<GraphTexture> all = reads.lighter;
  for (const auto& one : {reads.light, reads.depth, reads.veiled, reads.ahead, reads.reach}) {
    if (one) all.push_back(*one);
  }
  graph.pass({.name = step.name,
              .colors = {{.texture = step.to, .clear = {}}},
              .reads = std::move(all),
              .draw = [&input, lens, pipeline = step.pipeline, reads = std::move(reads)](Commands& commands) {
                // Igual a Push em shaders/focus.slang.
                struct Push {
                  std::uint64_t frame;
                  std::uint32_t light, depth, veiled, ahead, reach;
                  std::array<std::uint32_t, 3> lighter{};
                  float focus, blur;
                };
                const auto index = [&commands](const std::optional<GraphTexture>& one) {
                  return one ? commands.texture(*one).index : 0;
                };
                Push push{.frame = uploadFrame(commands, input, {}),
                          .light = index(reads.light),
                          .depth = index(reads.depth),
                          .veiled = index(reads.veiled),
                          .ahead = index(reads.ahead),
                          .reach = index(reads.reach),
                          .focus = lens.focus,
                          .blur = lens.blur};
                for (std::size_t i = 0; i < reads.lighter.size(); ++i)
                  push.lighter.at(i) = index(reads.lighter[i]);
                commands.use(pipeline);
                commands.push(std::as_bytes(std::span(&push, 1)));
                commands.draw(3);
              }});
}

}  // namespace

GraphTexture addFocus(Graph& graph, const FocusPipelines& pipelines, const FrameInput& input, Extent size,
                      GraphTexture light, const SceneTextures& scene, const Lens& lens) {
  const GraphTexture ahead = graph.texture("distância para o desfoque", size, Format::motion);
  add(graph, input, lens, {.name = "desfoque, distância", .pipeline = pipelines.ahead, .to = ahead},
      {.light = light, .depth = scene.depth, .veiled = scene.veiled, .ahead = {}, .reach = {}});

  const Extent blocks{.width = (size.width + 15) / 16, .height = (size.height + 15) / 16};
  const GraphTexture own = graph.texture("disco de cada bloco", blocks, Format::motion);
  add(graph, input, lens, {.name = "desfoque, blocos", .pipeline = pipelines.reach, .to = own},
      {.light = {}, .depth = {}, .veiled = {}, .ahead = ahead, .reach = {}});
  const GraphTexture reach = graph.texture("disco que chega ao bloco", blocks, Format::motion);
  add(graph, input, lens, {.name = "desfoque, alcance", .pipeline = pipelines.spread, .to = reach},
      {.light = {}, .depth = {}, .veiled = {}, .ahead = ahead, .reach = own});

  std::vector<GraphTexture> lighter;
  Extent side = size;
  for (const char* const name : {"luz pela metade", "luz por um quarto", "luz por um oitavo"}) {
    side = {.width = (side.width + 1) / 2, .height = (side.height + 1) / 2};
    const GraphTexture half = graph.texture(name, side, Format::hdr);
    const PipelineId pipeline = lighter.empty() ? pipelines.halve : pipelines.halveAgain;
    add(graph, input, lens, {.name = "desfoque, metades", .pipeline = pipeline, .to = half},
        {.light = lighter.empty() ? light : lighter.back(),
         .depth = {},
         .veiled = {},
         .ahead = ahead,
         .reach = {}});
    lighter.push_back(half);
  }
  const GraphTexture out = graph.texture("luz desfocada", size, Format::hdr);
  add(graph, input, lens, {.name = "desfoque", .pipeline = pipelines.blur, .to = out},
      {.light = light, .depth = {}, .veiled = {}, .ahead = ahead, .reach = reach, .lighter = lighter});
  return out;
}

}  // namespace adam
