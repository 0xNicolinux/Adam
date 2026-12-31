#pragma once
#include <array>
#include <cstdint>
#include <optional>

#include "base/image.hpp"
#include "gpu/graph.hpp"
#include "gpu/types.hpp"
#include "render/frame_data.hpp"
#include "render/overlay.hpp"
#include "render/scene.hpp"

namespace adam {

// Cada passada acrescenta a si mesma ao plano do quadro. input precisa viver até ele ser desenhado.

// A profundidade vista pelo sol, em quatro pedaços, e pelas lâmpadas.
struct ShadowMaps {
  GraphTexture sun, lamps;
};
struct ShadowPipelines {
  PipelineId object, solid, particles;
};
ShadowMaps addShadows(Graph& graph, const ShadowPipelines& pipelines, const FrameInput& input);
// A distância de cada ponto e para onde ele aponta, antes de calcular a luz.
struct DepthTextures {
  GraphTexture depth, normals;
};
DepthTextures addDepth(Graph& graph, PipelineId pipeline, const FrameInput& input, Extent size);
struct OcclusionPipelines {
  PipelineId trace, calm;
};
// Quanto da luz do ambiente chega a cada ponto e, no segundo canal, quanto da do sol passa rente a ele.
GraphTexture addOcclusion(Graph& graph, const OcclusionPipelines& pipelines, const FrameInput& input,
                          const Shade& shade, const DepthTextures& depth, Extent size);
// A luz que cada bloco da cena devolve, neste quadro e no anterior.
struct GridTextures {
  GraphTexture now, before;
};
struct BouncePipelines {
  PipelineId blocks, light, gather, smooth;
};
GridTextures gridTextures(Graph& graph, bool even);
// quarter, de 0 a 3, é que parte dos blocos recebe luz de novo; o resto guarda a do quadro anterior. 4:
// todos.
void addBlocks(Graph& graph, const BouncePipelines& pipelines, const FrameInput& input,
               const GridTextures& grid, const ShadowMaps& shadows, std::uint32_t quarter);
// A luz do ambiente que chega a cada ponto: a do céu à vista e a que rebate no que há em volta.
// even alterna a cada quadro; fresh: o anterior não serve.
struct BounceTurn {
  bool even = false, fresh = true;
};
// O da imagem mostrada e o da cena calculada.
struct BounceSizes {
  Extent whole, inside;
};
GraphTexture addBounce(Graph& graph, const BouncePipelines& pipelines, const FrameInput& input,
                       const GridTextures& grid, const DepthTextures& depth, BounceSizes sizes,
                       BounceTurn turn);
// A cena iluminada, em luz sem teto, a distância de cada ponto e quanto ele andou na tela. Para os reflexos,
// para onde ele aponta, já com o relevo, e o acabamento: a raiz da cor que volta de frente e o polimento.
struct SceneTextures {
  GraphTexture light, depth, motion, normals = {}, coat = {};
  std::optional<GraphTexture> veiled = {};  // a distância do que deixa ver através, e quanto ela conta
};
// O que a luz da cena lê de outras passadas. waterShadow é a água vista pelo sol: tinge o que está no fundo.
struct SurfaceReads {
  ShadowMaps shadows;
  GraphTexture depth;
  std::optional<GraphTexture> waterShadow, occlusion, bounce = {}, grid = {};
};
SceneTextures addSurfaces(Graph& graph, PipelineId pipeline, const FrameInput& input, Extent size,
                          const SurfaceReads& from);
// Pinta o céu onde nada foi desenhado.
void addSky(Graph& graph, PipelineId pipeline, const FrameInput& input, const SceneTextures& scene);

// Monta a cena de input.rays, se há uma, para as passadas seguintes. pose põe na pose quem segue ossos.
void addRaise(Graph& graph, PipelineId pose, FrameInput& input);

struct MirrorPipelines {
  PipelineId trace, sum;
};
// Soma à cena o que as superfícies polidas refletem. Devolve só os reflexos.
GraphTexture addMirrors(Graph& graph, const MirrorPipelines& pipelines, const FrameInput& input,
                        const SceneTextures& scene, const SurfaceReads& from, Extent size);

// O acabamento que o jogo escreveu, por cima da imagem pronta.
GraphTexture addScreen(Graph& graph, PipelineId pipeline, const FrameInput& input, Extent size,
                       GraphTexture image, GraphTexture depth, const ScreenLook& look);

struct WaterPipelines {
  PipelineId shadow, under, water, nearest, fading, spray;
};
GraphTexture addWaterShadow(Graph& graph, PipelineId pipeline, const FrameInput& input);
// Devolve a cena vista através da água.
SceneTextures addWater(Graph& graph, const WaterPipelines& pipelines, const FrameInput& input, Extent size,
                       const SceneTextures& scene, const ShadowMaps& shadows, GraphTexture waterShadow,
                       std::optional<GraphTexture> grid);
struct PoolPipelines {
  // open: a mesma água sem os raios da placa, que a água aberta não usa. Só de estarem no shader, eles dobram
  // o custo dele.
  PipelineId copy, pool, open;
};
// Devolve a cena com uma camada de input.pools, a água parada.
SceneTextures addPools(Graph& graph, const PoolPipelines& pipelines, const FrameInput& input,
                       std::uint32_t layer, Extent size, const SceneTextures& scene,
                       const ShadowMaps& shadows, std::optional<GraphTexture> grid,
                       std::optional<GraphTexture> weather);
// Desenha por cima da cena o que deixa ver através e é desta hora do quadro. Anota a distância em
// scene.veiled.
struct VeilPipelines {
  // shrink e mix levam à metade do lado, e de volta, os que são coarse.
  PipelineId object, particles, shrink, mix;
};
void addVeils(Graph& graph, const VeilPipelines& pipelines, const FrameInput& input, std::uint32_t stage,
              Extent size, SceneTextures& scene, const ShadowMaps& shadows,
              std::optional<GraphTexture> waterShadow, std::optional<GraphTexture> grid,
              std::optional<GraphTexture> mist);
struct MistPipelines {
  PipelineId air, calm, sum, beams, mix;
};
// Mistura à cena a neblina de input.mist. Devolve a neblina pronta, para os transparentes.
GraphTexture addMistPasses(Graph& graph, const MistPipelines& pipelines, const FrameInput& input,
                           Extent inside, const SceneTextures& scene, const ShadowMaps& shadows,
                           std::optional<GraphTexture> grid, bool even);
struct CloudPipelines {
  PipelineId volume, weather, march, mix, shafts;
};
// O ruído delas, que fica na placa enquanto houver nuvens. fresh: ele ainda não está lá.
struct CloudNoise {
  GraphTexture volume, weather;
};
CloudNoise addCloudNoise(Graph& graph, const CloudPipelines& pipelines, bool fresh);
// Mistura à cena a camada de nuvens.
void addClouds(Graph& graph, const CloudPipelines& pipelines, const FrameInput& input, Extent inside,
               const SceneTextures& scene, const CloudNoise& noise);
// E os raios de sol entre as coisas.
void addShafts(Graph& graph, PipelineId pipeline, const FrameInput& input, const SceneTextures& scene);
struct ShutterPipelines {
  PipelineId largest, blur;
};
// Devolve a luz com o rastro do que se moveu. open é a parte do quadro em que o obturador fica aberto.
GraphTexture addShutter(Graph& graph, const ShutterPipelines& pipelines, const FrameInput& input, Extent size,
                        Extent inside, GraphTexture light, const SceneTextures& scene, float open);
// Soma os quadros anteriores a este. past e kept trocam de lugar a cada quadro.
struct History {
  GraphTexture past, kept;
  GraphTexture pastAhead, keptAhead;  // e a que distância estava o que cada ponto mostra
  std::array<float, 2> jitter{};      // o desvio deste quadro, em pontos de scene
  bool fresh = true;                  // não há quadro anterior
};
void addTemporal(Graph& graph, PipelineId pipeline, const FrameInput& input, const SceneTextures& scene,
                 const History& history);
// O que a última passada mostra. O padrão é a imagem final; o resto serve para ver etapas.
enum class ToneMode : std::uint32_t { final, depth, light, enlarged };
struct Finish {
  ToneMode mode = ToneMode::final;
  float exposure = 1, crisping = 0, time = 0;
  Grade grade;
  std::optional<GraphTexture> bloom, mean;
};
GraphTexture addTones(Graph& graph, PipelineId pipeline, Extent size, GraphTexture source,
                      const Finish& finish);

// Amplia cada ponto para um quadrado de times pontos: pixel art.
GraphTexture addEnlarged(Graph& graph, PipelineId pipeline, Extent size, GraphTexture source,
                         std::uint32_t times);

// Devolve a luz com o que está fora de foco espalhado.
struct FocusPipelines {
  PipelineId ahead, reach, spread, halve, halveAgain, blur;
};
GraphTexture addFocus(Graph& graph, const FocusPipelines& pipelines, const FrameInput& input, Extent size,
                      GraphTexture light, const SceneTextures& scene, const Lens& lens);

struct BloomPipelines {
  PipelineId down, up, mean;
};
// Como a claridade média passa de um quadro para o outro.
struct MeanHistory {
  GraphTexture past, kept;
  float part = 1;  // quanto dela muda neste quadro; 1 esquece o passado
};
// Devolve a luz espalhada em volta do que é claro. Com mean, mede também a claridade média.
GraphTexture addBloom(Graph& graph, const BloomPipelines& pipelines, Extent size, GraphTexture light,
                      const std::optional<MeanHistory>& mean);

struct OverlayPipelines {
  PipelineId draw, mask, compose, replace, filter;
};
// Desenha a interface por cima da imagem pronta.
GraphTexture addOverlay(Graph& graph, const OverlayPipelines& pipelines, Extent size, GraphTexture scene,
                        const Overlay& overlay);

}  // namespace adam
