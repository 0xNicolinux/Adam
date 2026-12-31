#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "base/image.hpp"
#include "gpu/commands.hpp"
#include "gpu/graph.hpp"
#include "gpu/types.hpp"
#include "render/frame_data.hpp"
#include "render/lights.hpp"
#include "render/passes/passes.hpp"

namespace adam {

ShadowMaps addShadows(Graph& graph, const ShadowPipelines& pipelines, const FrameInput& input) {
  const auto add = [&](const char* name, std::uint32_t side, std::size_t first, std::size_t last) {
    const Extent size{.width = side, .height = side};
    const GraphTexture atlas = graph.kept(name, size, Format::depth);
    // Se parte da imagem ainda serve, cada vista limpa só o pedaço dela.
    const bool whole =
        std::ranges::none_of(std::span(input.views).subspan(first, last - first), &ShadowView::kept);
    graph.pass({.name = name,
                .depth = Target{.texture = atlas,
                                .clear = whole ? std::optional(std::array<float, 4>{}) : std::nullopt},
                .draw = [&input, pipelines, first, last, whole](Commands& commands) {
                  if (first == last) return;
                  const ObjectData objects = uploadObjects(commands, input);
                  const std::vector<std::uint64_t> emitters = uploadEmitters(commands, input);
                  for (std::size_t i = first; i < last; ++i) {
                    const ShadowView& view = input.views.at(i);
                    if (view.kept) continue;
                    commands.area(view.tile);
                    if (!whole) commands.wipe(view.tile);
                    const std::uint64_t address = commands.upload(std::as_bytes(std::span(&view.data, 1)));
                    drawObjects(commands,
                                {.common = pipelines.object,
                                 .own = &GamePipelines::shadows,
                                 .solidCommon = pipelines.solid,
                                 .solidOwn = &GamePipelines::solidShadows},
                                input, objects, address, view.drawings);
                    if (view.sparks.empty()) continue;
                    commands.use(pipelines.particles);
                    for (const std::uint32_t one : view.sparks) {
                      // Igual a Push em shaders/particles.slang.
                      const std::array<std::uint64_t, 3> push{0, emitters.at(one), address};
                      commands.push(std::as_bytes(std::span(push)));
                      commands.draw(input.showers.at(one).count * 6);
                    }
                  }
                }});
    return atlas;
  };
  // Sem lâmpadas, a imagem delas é um ponto só: existe para o shader ter o que ler.
  const std::size_t all = input.views.size();
  return {.sun = add("sombras do sol", input.sunSide, 0, cascades),
          .lamps = add("sombras das lâmpadas", all > cascades ? atlasSize : 1, cascades, all)};
}

}  // namespace adam
