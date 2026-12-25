#pragma once
#include <array>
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
// A cena iluminada, em luz sem teto, a distância de cada ponto e quanto ele andou na tela.
struct SceneTextures {
  GraphTexture light, depth, motion;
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
SceneTextures addWater(Graph& graph, const WaterPipelines& pipelines, const FrameInput& input, Extent size,
                       const SceneTextures& scene, GraphTexture atlas, GraphTexture shadow);
// Soma os quadros anteriores a este. past e kept trocam de lugar a cada quadro.
struct History {
  GraphTexture past, kept;
  std::array<float, 2> jitter{};  // o desvio deste quadro, em pontos de scene
  bool fresh = true;              // não há quadro anterior
};
void addTemporal(Graph& graph, PipelineId pipeline, const SceneTextures& scene, const History& history);
// O que a última passada mostra. O padrão é a imagem final; o resto serve para ver etapas.
enum class ToneMode : std::uint32_t { final, depth, light };
GraphTexture addTones(Graph& graph, PipelineId pipeline, Extent size, GraphTexture source, ToneMode mode,
                      float exposure, float crisping);

}  // namespace adam
