#pragma once
#include <cstdint>
#include <optional>

#include "base/image.hpp"
#include "gpu/graph.hpp"
#include "gpu/types.hpp"
#include "render/frame_data.hpp"

namespace adam {

// Cada passada acrescenta a si mesma ao plano do quadro. input precisa viver até ele ser desenhado.

// Devolve o atlas com a profundidade vista por cada luz.
GraphTexture addShadows(Graph& graph, PipelineId pipeline, const FrameInput& input);
// A cena iluminada, em luz sem teto, e a distância de cada ponto.
struct SceneTextures {
  GraphTexture light, depth;
};
// waterShadow é a água vista pelo sol, se houver água: ela tinge o que está no fundo.
SceneTextures addSurfaces(Graph& graph, PipelineId pipeline, const FrameInput& input, Extent size,
                          GraphTexture atlas, std::optional<GraphTexture> waterShadow);
// Pinta o céu onde nada foi desenhado.
void addSky(Graph& graph, PipelineId pipeline, const FrameInput& input, const SceneTextures& scene);

struct WaterPipelines {
  PipelineId shadow, under, water, spray;
};
GraphTexture addWaterShadow(Graph& graph, PipelineId pipeline, const FrameInput& input);
// Devolve a cena vista através da água.
GraphTexture addWater(Graph& graph, const WaterPipelines& pipelines, const FrameInput& input, Extent size,
                      const SceneTextures& scene, GraphTexture atlas, GraphTexture shadow);
// O que a última passada mostra. O padrão é a imagem final; o resto serve para ver etapas.
enum class ToneMode : std::uint32_t { final, depth, light };
GraphTexture addTones(Graph& graph, PipelineId pipeline, Extent size, GraphTexture source, ToneMode mode,
                      float exposure);

}  // namespace adam
