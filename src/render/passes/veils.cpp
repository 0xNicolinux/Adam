#include <algorithm>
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

void addVeils(Graph& graph, const VeilPipelines& pipelines, const FrameInput& input, std::uint32_t stage,
              Extent size, SceneTextures& scene, const ShadowMaps& shadows,
              std::optional<GraphTexture> waterShadow, std::optional<GraphTexture> grid,
              std::optional<GraphTexture> mist) {
  if (std::ranges::none_of(input.veils, [stage](const Veil& veil) { return veil.stage == stage; })) return;
  std::vector<GraphTexture> reads = {scene.depth, shadows.sun, shadows.lamps};
  if (waterShadow) reads.push_back(*waterShadow);
  if (grid) reads.push_back(*grid);
  if (mist) reads.push_back(*mist);
  const bool first = !scene.veiled;
  if (first) scene.veiled = graph.texture("distância dos transparentes", size, Format::motion);
  graph.pass(
      {.name = "transparentes",
       .colors = {{.texture = scene.light, .clear = {}},
                  {.texture = *scene.veiled,
                   .clear = first ? std::optional(std::array<float, 4>{}) : std::nullopt}},
       .reads = std::move(reads),
       .draw = [&input, stage, pipelines, scene, shadows, waterShadow, grid, mist](Commands& commands) {
         // Igual a Push em shaders/particles.slang.
         struct Push {
           std::uint64_t frame, emitter, view = 0;
         };
         const std::uint64_t frame = uploadFrame(commands, input,
                                                 {.sunShadow = shadows.sun,
                                                  .lampShadow = shadows.lamps,
                                                  .waterShadow = waterShadow,
                                                  .occlusion = {},
                                                  .depth = scene.depth,
                                                  .grid = grid,
                                                  .mist = mist,
                                                  .rays = true});
         const ObjectData objects = uploadObjects(commands, input);
         const std::vector<std::uint64_t> emitters = uploadEmitters(commands, input);
         for (const Veil& veil : input.veils) {
           if (veil.stage != stage) continue;
           if (veil.object) {
             drawObjects(commands, {.common = pipelines.object, .own = &GamePipelines::veil}, input, objects,
                         frame, {*veil.object});
             continue;
           }
           const Push push{.frame = frame, .emitter = emitters.at(veil.emitter)};
           commands.use(pipelines.particles);
           commands.push(std::as_bytes(std::span(&push, 1)));
           commands.draw(veil.count * 6);
         }
       }});
}

}  // namespace adam
