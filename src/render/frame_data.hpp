#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "estado/model.hpp"
#include "estado/schema.hpp"
#include "estado/spark.hpp"
#include "estado/wave.hpp"
#include "gpu/graph.hpp"
#include "gpu/types.hpp"
#include "render/levels.hpp"
#include "render/matrix.hpp"

namespace adam {

// Os jeitos de desenhar um objeto com o shader do jogo.
struct GamePipelines {
  PipelineId depth, surfaces, shadows, veil, blocks;
  PipelineId solidShadows;  // a sombra de quem é inteiro
  bool cuts = false;        // surface() pode abrir furos: ninguém com ele é inteiro
  bool bends = false;       // bend() muda a forma
  float bendReach = 0.5F;   // até onde bend() leva um vértice, em metros
};

// As structs que a placa lê. Cada uma tem uma igual em shaders/scene.slang.
struct InstanceData {
  std::array<Row, 3> rows, past;
  Vec3 tint;
  float glow = 0;
  std::uint32_t image = 0, relief = 0;
  float opacity = 1;
  std::uint32_t kind = 0;  // softEdge | flatModel | stained, e o terreno a partir de groundShift
  std::uint32_t bones = 0,
                pastBones = 0;  // onde começam em FrameInput::bones, contando de 1; 0 = não segue ossos
  float gloss = 0, soft = 0;
  float metal = 0;
  std::uint32_t finish = 0;
  std::uint32_t extra = 0;  // a imagem que só o shader do jogo lê
  std::uint32_t unused = 0;
  Vec3 dials;  // os números do shader do jogo
  float free = 0;
  Vec3 dialTint;
  float free2 = 0;
};
constexpr std::uint32_t softEdge = 1;
constexpr std::uint32_t flatModel = 2;
constexpr std::uint32_t stained = 4;     // as marcas pegam nele
constexpr std::uint32_t repeated = 8;    // a imagem se repete fora de 0 a 1
constexpr std::uint32_t coarse = 16;     // um transparente calculado em um quarto dos pontos
constexpr std::uint32_t shadeless = 32;  // não faz sombra
constexpr std::uint32_t unbroken = 64;   // a imagem não tem furos
constexpr std::uint32_t groundShift = 8;
static_assert(sizeof(InstanceData) == 192);

// Um terreno e as texturas dele. slope e above vão de nada a tudo.
struct GroundLayerData {
  std::uint32_t image = 0, relief = 0;
  float scale = 1, gloss = 0;
  Span slope, above;
  std::uint32_t paint = 0;
  std::array<std::uint32_t, 3> unused{};
};
struct GroundData {
  std::array<std::uint32_t, maxGroundPaints> paints{};
  std::uint32_t count = 0;
  std::uint32_t unused = 0;
  std::array<GroundLayerData, maxGroundLayers> layers;
};
static_assert(sizeof(GroundData) == 400);

struct ShadowViewData {
  Matrix matrix;
  std::array<float, 4> tile;
  std::array<float, 4> texel;
  float time = 0;           // só para o shader do jogo
  std::uint32_t noise = 0;  // a tabela de sorteios
  std::array<float, 2> unused{};
  std::array<float, 4> curve{};  // a câmera e, em w, 1 sobre o raio do planeta
};
static_assert(sizeof(ShadowViewData) == 128);

struct LampData {
  Vec3 at;
  float reach = 0;
  Vec3 light;
  std::uint32_t firstView = 0;  // noShadow se ela não faz sombra
};
constexpr std::uint32_t noShadow = ~0U;
static_assert(sizeof(LampData) == 32);

struct WakeData {
  float x = 0, skin = 0, breadth = 0, strength = 0, time = 0;
  std::uint32_t joined = 0;  // 1 = segue até o próximo da lista
};
static_assert(sizeof(WakeData) == 24);

// O que boia na água. Os eixos são os do objeto; side já vem de along e up.
struct HullData {
  Vec3 at;
  float halfLong = 0;
  Vec3 along;
  float halfWide = 0;
  Vec3 up;
  float deep = 0;
  Vec3 side;
  float froth = 0;
};
static_assert(sizeof(HullData) == 64);

struct WaterData {
  Vec3 at;
  float age = 0, peel = 0, travel = 0, aging = 0, clarity = 1;
  Vec3 deep;
  float center = 0;
  Vec3 shallow;
  std::uint32_t shadow = 0;
  std::uint32_t ages = 0, points = 0, columns = 0, rows = 0;
  ShadowViewData sun;
  std::uint64_t net = 0, traits = 0, us = 0, xs = 0;
  std::uint32_t traitAges = 0, traitPoints = 0;
  float seabed = 1;
  std::uint32_t wakeCount = 0;
  std::uint64_t wakes = 0;
  std::array<float, 4> wakeArea{};  // menor x e skin, maior x e skin que algum rastro alcança
  std::uint64_t hulls = 0;
  std::uint32_t hullCount = 0;
  float size = 1;
  float low = 0, high = 0;      // a parte do mar que é desta onda
  float facing = 1, aside = 0;  // cosseno e seno do giro do mar
  float ragged = 0;
  std::uint32_t swellCount = 0;
  std::array<std::array<float, 4>, 4> swells{};  // rumo em x e z, giro de agora e altura
};
static_assert(sizeof(WaterData) == 384);

// Os cubos de blocos em volta da câmera, do mais fino ao mais largo.
constexpr std::size_t gridLevels = 5;
struct GridData {
  std::array<Vec3, gridLevels> corners;
  std::array<float, gridLevels> cells{};
  std::uint32_t atlas = 0, before = 0;  // a luz deles neste quadro e no anterior; 0 = não há
};
static_assert(sizeof(GridData) == 88);

// Água parada e os anéis nela. Iguais em shaders/pool.slang.
struct RingData {
  float x = 0, z = 0, age = 0, height = 0;
};
struct PoolData {
  Vec3 at;
  float clear = 1;
  Vec3 right;
  float waves = 0;
  Vec3 up;
  float waveSize = 1;
  Vec3 forward;
  float foam = 0;
  Vec3 half;
  float top = 0;
  Vec3 color;
  float time = 0;
  std::array<float, 2> wind{}, flow{};
  std::uint64_t rings = 0;
  std::uint32_t ringCount = 0;
  float ringReach = 0;
  std::array<std::array<float, 4>, 7>
      kinds{};  // de cada onda: rumo vezes 2π sobre o comprimento, giro de agora e altura
};
static_assert(sizeof(PoolData) == 240);

// Uma marca: os eixos divididos por meio lado, como em FogData.
struct DecalData {
  Vec3 at;
  float show = 1;
  Vec3 right;
  float gloss = -1;
  Vec3 up;
  float metal = -1;
  Vec3 forward;
  std::uint32_t image = 0;
  Vec3 tint;
  std::uint32_t relief = 0;
};
static_assert(sizeof(DecalData) == 80);

// Um pedaço de neblina: os eixos dele divididos por meio lado.
struct FogData {
  Vec3 at;
  float thick = 0;
  Vec3 right;
  float edge = 1;
  Vec3 up;
  float unused = 0;
  Vec3 forward;
  float spare = 0;
  Vec3 color;
  float last = 0;
};
static_assert(sizeof(FogData) == 80);

struct MistData {
  Vec3 color;
  float thick = 0;  // quanto ela apaga por metro
  Vec3 wind;
  float top = 0;
  float fade = 1, patches = 0, patchSize = 1, forward = 0;
  float near = 0, far = 1, curve = 0, part = 1;  // as fatias, e quanto deste quadro entra na soma
  std::uint64_t fogs = 0;
  std::uint32_t count = 0;
  std::uint32_t before = 0, summed = 0;  // o quadro anterior e a neblina pronta; 0 = não há
  std::uint32_t turn = 0;                // muda o sorteio a cada quadro
  std::uint32_t sunnyBefore = 0;         // e quanto do ar estava ao sol
  std::uint32_t unused = 0;
};
static_assert(sizeof(MistData) == 96);

// Uma foto do céu em volta.
struct SkyPhotoData {
  std::uint32_t image = 0;  // 0 = não há
  float turn = 0;           // em voltas
};

struct FrameData {
  Matrix clip;
  std::array<float, 4> sunFrom, sunLight, skyLight, groundLight;
  std::uint64_t lamps = 0, views = 0;
  std::uint32_t lampCount = 0, sunShadow = 0;
  std::uint64_t water = 0;
  std::array<float, 4> eye{}, right{}, up{}, forward{}, backdrop{}, zenith{};
  std::uint32_t dome = 0, shapes = 0;
  float time = 0;
  std::uint32_t sea = 0;
  std::array<float, 2> jitter{};
  std::uint32_t noise = 0, lampShadow = 0;
  std::uint64_t past = 0, clusters = 0;
  std::uint32_t occlusion = 0;
  float turn = 0;
  std::uint32_t depth = 0, hard = 0;
  std::uint64_t grounds = 0, grid = 0;
  float bounce = 0;  // quanto da luz do ambiente vem dos blocos
  std::uint32_t bounced = 0;
  float subject = 0;
  float barred = 0;  // quanto uma onda tapa essa linha, de 0 a 1
  std::uint64_t mist = 0;
  std::uint32_t misty = 0;  // 1 = a neblina está pronta para ler
  std::uint32_t decalCount = 0;
  std::uint64_t decals = 0, decalClusters = 0;
  std::uint64_t ponds = 0;
  std::uint32_t pondCount = 0;
  float stirred = 0;  // de 1, a luz acabou de mudar, a 0
  std::uint64_t rayParts = 0, instances = 0;
  std::uint64_t solids = 0;  // a cena dos raios; 0 = a placa não os segue
  std::array<SkyPhotoData, 2> photos;
  float photoMix = 0, photoPower = 1;
  std::array<std::uint32_t, 2> around{};  // a luz do céu em volta; 0 = não há
  std::array<float, 2> aroundTurn{};      // em voltas
  float aroundPower = 1;
  float shafts = 0;  // raios de sol entre as coisas
  // O ar e a camada de nuvens, na ordem de shaders/scene.slang.
  std::array<float, 4> air{}, airTint{}, sheet{}, sheetTint{}, sheetWind{};
  float bend = 0;             // 1 sobre o raio do planeta (render/curve.hpp)
  float dip = 0;              // quantos radianos o horizonte fica abaixo da altura dos olhos
  std::uint32_t rippled = 0;  // as ondinhas do vento na água
  std::uint32_t quick =
      0;  // de 1 a 512, o número do quadro em uma tela rápida, em que cada um pode somar menos
};
static_assert(sizeof(FrameData) == 568);

// Um pedaço de modelo na cena dos raios.
struct RayPartData {
  std::uint64_t vertices = 0, indices = 0;
  std::uint32_t instance = 0;
  std::uint32_t own = 0;  // 1 = tem um shader do jogo
};
static_assert(sizeof(RayPartData) == 24);

// Uma esfera em volta de um objeto ou do que uma luz alcança.
struct Ball {
  Vec3 at;
  float radius = 0;
};

// Parte de um Batch: os objetos dele que aparecem em uma vista. first conta em FrameInput::order.
struct Drawing {
  std::uint32_t batch = 0, first = 0, count = 0;
  std::uint32_t level = 0;  // em Batch::levels
  bool solid = false;       // só objetos inteiros, em uma vista de sombra
};

// Quantas vistas cobrem o que o sol ilumina, da mais nítida à mais larga.
constexpr std::size_t sunViews = 4;
// Quantas lâmpadas fazem sombra ao mesmo tempo: seis vistas de cada uma cabem no atlas com 256 pontos de
// lado.
constexpr std::size_t lampSlots = 42;

// Uma vista de sombra: a matriz, o pedaço do atlas em que ela é desenhada e quem aparece nela.
struct ShadowView {
  ShadowViewData data;
  Rect tile;
  std::vector<Drawing> drawings;
  std::vector<std::uint32_t> sparks;  // que emissores
  std::uint32_t place = 0;            // de uma lâmpada: que face do atlas é esta
  Vec3 from = {};                     // e onde ela está
  bool kept = false;                  // a imagem de um quadro anterior ainda serve: não é desenhada
};

// Quem solta partículas. Os campos vêm do componente emitter; cada partícula é calculada na placa.
struct EmitterData {
  Vec3 at;
  float rate = 0;
  Vec3 launch;
  float lifetime = 0;
  Vec3 scatter;
  float drag = 0;
  Vec3 area;
  float pull = 0;
  Vec3 drift;
  float phase = 0;
  Vec3 colorStart;
  float sizeStart = 0;
  Vec3 colorEnd;
  float sizeEnd = 0;
  float density = 0, glow = 0, additive = 0, spin = 0, stretch = 0;
  std::int32_t newest = 0, last = 0;
  std::uint32_t image = 0, seed = 0, slots = 0;
  std::uint64_t legs = 0;  // só ao desenhar
  Vec3 veer;
  std::uint32_t unused = 0;
};
static_assert(sizeof(EmitterData) == 176);

// As partículas vivas de um emissor: quantas são, uma esfera com todas e os voos das que batem.
struct Shower {
  std::uint32_t count = 0;
  Ball ball;
  std::span<const SparkFlight> flights;
};

// Todos os objetos do mesmo modelo, desenhados de uma vez.
struct Batch {
  std::string model;  // e qual pedaço dele
  std::uint32_t part = 0;
  std::uint32_t corners = 0;  // quantos vértices
  BufferId vertices, indices;
  std::optional<BufferId> holds;
  std::span<const Level> levels;  // da inteira à mais leve; vive em Assets
  std::uint32_t first = 0, count = 0;
  const GamePipelines* game = nullptr;  // vazio: o shader da engine
  bool veiled = false;                  // deixam ver através: são desenhados um a um, depois de todo o resto
};

// Nada no objeto deixa ver através dele, a não ser que o shader do jogo abra furos.
[[nodiscard]] bool isSolid(const InstanceData& instance);

// Algo que deixa ver através: um objeto ou as partículas de um emissor.
struct Veil {
  float away = 0;
  std::optional<Drawing> object;
  std::uint32_t emitter = 0, count = 0;
  Vec3 at = {};
  bool coarse = false;
  // 0 = antes do mar; n = antes da camada n das águas paradas; last = depois de todas. De render/stages.hpp.
  static constexpr std::uint32_t last = ~0U;
  std::uint32_t stage = last;
};

// O que da água fica na placa de um quadro para o outro.
struct WaterBuffers {
  BufferId net, traits, us, xs, indices;
  std::uint32_t indexCount = 0;
};
struct WaterInput {
  std::vector<WaterData> waves;  // da mais perto da praia à mais longe
  std::vector<EntityId> ids;
  std::vector<WakeData> wakes;
  std::array<float, 4> wakeArea{};
  std::vector<HullData> hulls;
  WaterBuffers buffers;
  std::vector<Wave> sea;  // as mesmas ondas, para as contas daqui
};

struct PoolInput {
  PoolData data;
  std::vector<RingData> rings;
  std::uint32_t layer = 0;  // as de uma camada não se tapam; as de trás vêm primeiro
};

// O que o antisserrilhado precisa saber do quadro anterior.
struct PastFrame {
  FrameData frame;
  std::optional<WaterInput> water;
  GridData grid;
  std::optional<MistData> mist;
};

// Uma malha que segue ossos, posta na pose por uma passada: cada fileira dela guarda posedAcross vértices.
constexpr std::uint32_t posedAcross = 1024;
struct PosedMesh {
  std::uint32_t batch = 0, instance = 0;
  std::uint32_t row = 0;
  Level level;
};
// A cena que os raios percorrem.
struct RayInput {
  struct Part {
    BufferId vertices, indices;
    std::uint32_t first = 0, instance = 0;
    bool own = false;
    std::optional<std::uint32_t> posed;  // em posed
  };
  std::vector<Part> parts;
  std::vector<PlacedSolid> placed;  // um para cada um de parts
  std::vector<PosedMesh> posed;
  std::uint32_t rows = 0;  // de todos os de posed
  GraphBuffer skins;       // os vértices deles
};

// Um quadro pronto para as passadas.
struct FrameInput {
  FrameData frame;
  PastFrame past;
  std::vector<InstanceData> instances;
  std::vector<Rows> bones;
  std::vector<GroundData> grounds;
  std::vector<Batch> batches;
  std::vector<Ball> balls;           // de cada um de instances
  std::vector<std::uint32_t> order;  // índices em instances, na ordem que cada Drawing pede
  std::vector<Drawing> seen;         // o que a câmera vê
  std::vector<Veil> veils;           // do mais longe ao mais perto
  std::vector<EmitterData> emitters;
  std::vector<Shower> showers;  // de cada um de emitters
  std::vector<LampData> lamps;
  std::vector<std::uint32_t> clusters;  // quais lâmpadas alcançam cada pedaço da vista: um bit por lâmpada
  std::uint32_t sunSide = 4096;         // da imagem com as sombras do sol
  // As do sol que este quadro aproveita, com a vista com que foram desenhadas.
  std::array<std::optional<ShadowViewData>, sunViews> sunKept;
  // Que lâmpada está em cada lugar do atlas, pelo ponto em que ela fica. Entra com o do quadro anterior.
  std::array<std::optional<Vec3>, lampSlots> lampPlaces;
  std::vector<ShadowView> views;  // as quatro do sol e seis por lâmpada com sombra
  std::optional<WaterInput> water;
  GridData grid;
  bool gridKept = false;                                // é a do quadro anterior, com a luz dela
  std::array<std::vector<Drawing>, gridLevels> blocks;  // o que entra em cada cubo
  std::vector<FogData> fogs;
  std::vector<DecalData> decals;
  std::vector<PoolInput> pools;  // da mais longe à mais perto
  std::uint32_t poolLayers = 0;
  std::vector<PoolData> ponds;               // as que devolvem luz: as mais perto e o mar
  std::vector<std::uint32_t> decalClusters;  // como clusters
  std::optional<MistData> mist;
  Vec3 backdrop;
  float exposure = 1;
  bool mirrors = false;  // algo reflete
  bool sharp = false;    // e o bastante para valer um raio
  std::optional<RayInput> rays;
};

// As imagens que a passada declarou que lê, das que os shaders acham pelo quadro.
struct FrameTextures {
  std::optional<GraphTexture> sunShadow = {}, lampShadow = {}, waterShadow = {}, occlusion = {}, depth = {};
  std::optional<GraphTexture> grid = {}, gridBefore = {}, bounce = {}, mist = {}, mistBefore = {},
                              sunnyBefore = {};
  bool rays = false;  // a passada segue raios
};

class Commands;
// Envia o quadro à placa e devolve o endereço dele.
[[nodiscard]] std::uint64_t uploadFrame(Commands& commands, const FrameInput& input,
                                        const FrameTextures& textures);

// Os endereços dos objetos, para desenhar várias listas deles na mesma passada.
struct ObjectData {
  std::uint64_t instances = 0, order = 0, bones = 0;
};
[[nodiscard]] ObjectData uploadObjects(Commands& commands, const FrameInput& input);
// O endereço de cada um de input.emitters.
[[nodiscard]] std::vector<std::uint64_t> uploadEmitters(Commands& commands, const FrameInput& input);
// O jeito de desenhar nesta passada: o da engine e qual dos do jogo toma o lugar dele. Vazio: nenhum.
struct WayToDraw {
  PipelineId common;
  PipelineId GamePipelines::* own = nullptr;
  // Para um Drawing de objetos inteiros.
  PipelineId solidCommon = {};
  PipelineId GamePipelines::* solidOwn = nullptr;
};
// view é o endereço que o shader recebe primeiro: o do quadro ou o de uma vista de sombra.
void drawObjects(Commands& commands, const WayToDraw& way, const FrameInput& input, const ObjectData& objects,
                 std::uint64_t view, const std::vector<Drawing>& drawings);

}  // namespace adam
