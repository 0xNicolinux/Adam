#include "render/renderer.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "base/error.hpp"
#include "base/image.hpp"
#include "base/meter.hpp"
#include "estado/schema.hpp"
#include "estado/services.hpp"
#include "estado/wave.hpp"
#include "estado/world.hpp"
#include "gpu/gpu.hpp"
#include "gpu/graph.hpp"
#include "gpu/types.hpp"
#include "render/assets.hpp"
#include "render/bounce.hpp"
#include "render/cull.hpp"
#include "render/curve.hpp"
#include "render/customs.hpp"
#include "render/decals.hpp"
#include "render/frame_data.hpp"
#include "render/lights.hpp"
#include "render/looks.hpp"
#include "render/matrix.hpp"
#include "render/mist.hpp"
#include "render/noise.hpp"
#include "render/overlay.hpp"
#include "render/passes/passes.hpp"
#include "render/pipelines.hpp"
#include "render/pools.hpp"
#include "render/quality.hpp"
#include "render/rays.hpp"
#include "render/scene.hpp"
#include "render/shrink.hpp"
#include "render/stages.hpp"
#include "render/stir.hpp"
#include "render/timeline.hpp"
#include "render/veils.hpp"
#include "render/water.hpp"

namespace adam {
namespace {

constexpr float near = 0.05F;
constexpr float reach = 1000;
constexpr float crisping = 0.8F;

Matrix cameraMatrix(const View& view, Extent size) {
  const float aspect = static_cast<float>(size.width) / static_cast<float>(size.height);
  const Matrix camera = lookAt(view.eye, view.toward, view.tilt);
  if (view.lens > 0) {
    const float scale = 1 / std::tan(view.lens * std::numbers::pi_v<float> / 360);
    return perspective(scale / aspect, scale, near) * camera;
  }
  // Sem perspectiva não há "perto": o que está atrás da câmera também conta, até um limite.
  return parallel(view.span * aspect / 2, view.span / 2, -reach, reach) * camera;
}

// Oito desvios bem espalhados dentro de um ponto (sequência de Halton). Ampliando, são precisos mais.
std::array<float, 2> jitterAt(std::size_t index, float scale) {
  const auto count = static_cast<std::size_t>(std::ceil(8 / (scale * scale)));
  const auto halton = [i = (index % count) + 1](std::size_t base) {
    float sum = 0;
    float part = 1;
    for (std::size_t left = i; left > 0; left /= base) {
      part /= static_cast<float>(base);
      sum += part * static_cast<float>(left % base);
    }
    return sum - 0.5F;
  };
  return {halton(2), halton(3)};
}

std::array<float, 4> wide(Vec3 v, float last = 0) { return {v.x, v.y, v.z, last}; }

// A câmera como três direções, para refazer o caminho de um ponto da tela até a cena.
void addCamera(const View& view, Extent size, FrameData& frame) {
  const float aspect = static_cast<float>(size.width) / static_cast<float>(size.height);
  const bool deep = view.lens > 0;
  const float half = deep ? std::tan(view.lens * std::numbers::pi_v<float> / 360) : view.span / 2;
  const Matrix camera = lookAt(view.eye, view.toward, view.tilt);
  const auto row = [&](std::size_t i, float s) {
    return Vec3{camera[i][0] * s, camera[i][1] * s, camera[i][2] * s};
  };
  frame.eye = wide(view.eye, deep ? near : 0);
  frame.right = wide(row(0, half * aspect));
  frame.up = wide(row(1, half));
  frame.forward = wide(row(2, -1), reach);
}

// Pouco mais que meio ponto da tela.
Slack slackOf(const View& view, Extent size) {
  const float half = view.lens > 0 ? std::tan(view.lens * std::numbers::pi_v<float> / 360) : view.span / 2;
  const float point = 0.6F * 2 * half / static_cast<float>(size.height);
  return view.lens > 0 ? Slack{.each = point, .eye = view.eye} : Slack{.base = point};
}

// Pixel art puro: quantos pontos da tela cada ponto do desenho ocupa. Acerta a vista para ele: cada ponto
// cobre sempre o mesmo pedaço da cena, e a câmera anda de ponto em ponto.
std::uint32_t enlarge(View& view, Extent window) {
  if (view.pixelRows == 0) return 1;
  view.antialias = false;
  // Se a janela não é múltipla, aparece um pouco mais da cena, e nunca menos.
  const std::uint32_t times = std::max(window.height / view.pixelRows, 1U);
  if (view.lens > 0) return times;
  const float side = view.span / static_cast<float>(view.pixelRows);
  const std::array<std::uint32_t, 2> shown = {(window.width + times - 1) / times,
                                              (window.height + times - 1) / times};
  view.span = side * static_cast<float>(shown[1]);
  const Matrix camera = lookAt(view.eye, view.toward, view.tilt);
  for (std::size_t i = 0; i < 2; ++i) {
    const Vec3 along{camera[i][0], camera[i][1], camera[i][2]};
    // Com um número ímpar de pontos, o centro da tela é o meio de um deles, e não a divisa entre dois.
    const float middle = shown.at(i) % 2 == 0 ? 0 : 0.5F;
    const float at = dot(along, view.eye) / side;
    const Vec3 off = along * ((std::round(at - middle) + middle - at) * side);
    view.eye = view.eye + off;
    view.toward = view.toward + off;
  }
  return times;
}

}  // namespace

Result<Renderer> Renderer::open(Gpu& gpu, Assets assets, Customs customs, const WaveShape* wave) {
  Renderer renderer(gpu, std::move(assets), std::move(customs));
  const Image table = noiseTable();
  const auto noise = gpu.texture({&table, 1});
  if (!noise) return std::unexpected(noise.error());
  renderer.noise_ = *noise;
  const auto ripples = gpu.texture(rippleTable());
  if (!ripples) return std::unexpected(ripples.error());
  renderer.ripples_ = *ripples;
  const auto pipelines = Pipelines::make(gpu, wave != nullptr);
  if (!pipelines) return std::unexpected(pipelines.error());
  renderer.pipelines_ = *pipelines;
  if (wave != nullptr) {
    auto mesh = WaterMesh::make(gpu, *wave);
    if (!mesh) return std::unexpected(mesh.error());
    renderer.water_ = *std::move(mesh);
  }
  return renderer;
}

Result<void> Renderer::reshape(const WaveShape& wave) {
  if (!water_) return std::unexpected(Error{"feche e abra o jogo para ele ganhar uma onda", "wave.luau"});
  auto mesh = WaterMesh::make(*gpu_, wave);
  if (!mesh) return std::unexpected(mesh.error());
  if (auto done = water_->release(*gpu_); !done) return done;
  water_ = *std::move(mesh);
  before_.reset();  // ele aponta para a malha antiga
  return {};
}

std::vector<Image> overlayLevels(Image image) {
  std::vector<Image> levels = shrink(std::move(image), Meaning::color, Holes::plain);
  for (Image& level : levels) {
    for (std::size_t i = 0; i < level.rgba.size(); i += 4) {
      for (std::size_t c = 0; c < 3; ++c) {
        level.rgba[i + c] = static_cast<std::uint8_t>((level.rgba[i + c] * level.rgba[i + 3] + 127) / 255);
      }
    }
  }
  return levels;
}

Result<OverlayImage> Renderer::keep(const std::vector<Image>& levels) {
  const auto texture = gpu_->texture(levels);
  if (!texture) return std::unexpected(texture.error());
  return OverlayImage{.number = texture->index};
}

namespace {

// As fotos do céu e quanto cada uma aparece.
Result<void> addPhotos(const Sky& sky, Assets& assets, FrameData& frame) {
  const std::array<std::pair<const std::string*, float>, 2> photos{
      {{&sky.photo, sky.photoTurn}, {&sky.photoNext, sky.photoNextTurn}}};
  for (std::size_t i = 0; i < photos.size(); ++i) {
    const auto& [name, turn] = photos.at(i);
    if (name->empty() || !sky.dome || (i == 1 && sky.photoMix <= 0)) continue;
    const auto image = assets.texture(*name, Meaning::color);
    if (!image) return std::unexpected(image.error());
    frame.photos.at(i) = {.image = image->index, .turn = turn / (2 * std::numbers::pi_v<float>)};
  }
  const std::array<const std::string*, 2> arounds{&sky.around, &sky.aroundNext};
  for (std::size_t i = 0; i < arounds.size(); ++i) {
    if (arounds.at(i)->empty() || (i == 1 && sky.photoMix <= 0)) continue;
    const auto image = assets.texture(*arounds.at(i), Meaning::around);
    if (!image) return std::unexpected(image.error());
    frame.around.at(i) = image->index;
    frame.aroundTurn.at(i) = photos.at(i).second / (2 * std::numbers::pi_v<float>);
  }
  frame.aroundPower = sky.aroundPower;
  frame.photoMix = sky.photoMix;
  frame.photoPower = sky.photoPower;
  return {};
}

// O ar ao longe e a camada de nuvens.
void addAir(const Scene& scene, float cloudSteps, FrameData& frame) {
  const Sky& sky = scene.sky;
  const CloudLayer& clouds = scene.clouds;
  frame.air = {sky.hazeStart, sky.hazeDrop, sky.hazeMost, sky.hazeGlow};
  frame.airTint = wide(sky.hazeTint, clouds.shadow);
  const bool shown = clouds.thick > 0 && clouds.top > clouds.base && scene.view.lens > 0;
  frame.sheet = {clouds.base, clouds.top, clouds.cover, shown ? clouds.thick : 0};
  frame.sheetTint = wide(clouds.tint, clouds.size);
  frame.sheetWind = wide(clouds.wind, cloudSteps);
  frame.shafts = scene.view.lens > 0 ? sky.rays : 0;
}

}  // namespace

Result<FrameInput> Renderer::prepare(const Scene& scene, Extent size, const DrawOptions& options) {
  FrameInput input;
  input.sunSide = options.quality.shadowSide;
  input.frame.clip = cameraMatrix(scene.view, size);
  input.frame.sunFrom = wide(scene.sky.sunFrom, scene.sky.disc);
  input.frame.sunLight = wide(scene.sky.sunLight);
  input.frame.skyLight = wide(scene.sky.skyLight);
  input.frame.groundLight = wide(scene.sky.groundLight);
  input.frame.noise = noise_.index;
  input.frame.rippled = ripples_.index;
  input.backdrop = scene.sky.backdrop;
  input.frame.backdrop = wide(scene.sky.backdrop, scene.sky.haze);
  input.frame.zenith = wide(scene.sky.zenith, scene.sky.clouds);
  input.frame.dome = scene.sky.dome ? 1 : 0;
  if (auto done = addPhotos(scene.sky, assets_, input.frame); !done) return std::unexpected(done.error());
  addAir(scene, options.quality.cloudSteps, input.frame);
  input.frame.hard = scene.view.antialias ? 0 : 1;
  input.frame.shapes = options.show == Show::shapes ? 1 : 0;
  // Volta a zero a cada hora: um número grande demais perderia os centésimos.
  input.frame.time = static_cast<float>(std::fmod(scene.seconds, 3600));
  input.frame.bounce = scene.shade.bounce;
  const bool jolted = before_ && scene.shade.bounce > 0 && stirred(before_->light, before_->looks, scene);
  // Dez quadros inteiros para a luz ir e voltar entre as paredes, e outros tantos para acalmar.
  stirred_ = jolted ? 1.6F : std::max(stirred_ - 0.06F, 0.0F);
  input.frame.stirred = std::min(stirred_, 1.0F);
  addCamera(scene.view, size, input.frame);
  input.frame.bend = curveOf(scene).bend;
  input.frame.dip = std::sqrt(2 * std::max(scene.view.eye.y, 0.0F) * input.frame.bend);
  const PastLooks past =
      before_ ? PastLooks{.looks = &before_->looks, .carried = scene.view.eye - before_->view.eye}
              : PastLooks{};
  if (auto done = addLooks(scene, past, assets_, customs_, input); !done)
    return std::unexpected(done.error());
  if (auto done = addDecals(scene, assets_, input); !done) return std::unexpected(done.error());
  const Slack slack = slackOf(scene.view, size);
  input.seen = pick(input, Sight(input.frame.clip), {}, false, slack);
  addMist(scene, input);
  addPools(scene, input);
  // Ao longe, uma sombra de um quadro atrás é igual à de agora: a terceira vista se refaz a cada dois quadros
  // e a quarta, a cada quatro, sem caírem no mesmo.
  const bool whole = !before_ || sunSide_ != input.sunSide || scene.view.lens <= 0;
  // Em uma tela rápida cada uma espera o dobro de quadros, que dá o mesmo tempo, e a segunda também espera
  // um.
  const bool quick = before_ && input.frame.time - before_->frame.frame.time < 0.012F;
  input.frame.quick = quick ? 1 + static_cast<std::uint32_t>(drawn_ % 512) : 0;
  if (!whole && quick && drawn_ % 2 == 0) input.sunKept[1] = sunViews_[1];
  if (!whole && drawn_ % (quick ? 4 : 2) != 0) input.sunKept[2] = sunViews_[2];
  if (!whole && (quick ? drawn_ % 8 != 2 : drawn_ % 4 != 1)) input.sunKept[3] = sunViews_[3];
  sunSide_ = input.sunSide;
  // A luz dos blocos também espera, no quadro em que a segunda sombra não espera.
  input.gridKept = !whole && quick && drawn_ % 2 != 0 && stirred_ <= 0 && before_->frame.grid.cells[0] > 0;
  if (input.gridKept) input.grid = before_->frame.grid;
  if (scene.shade.bounce > 0 && !input.gridKept) addGrid(scene.view, input);
  const float aspect = static_cast<float>(size.width) / static_cast<float>(size.height);
  input.lampPlaces = lampPlaces_;
  if (auto done = addLights(scene, aspect, slack, input); !done) return std::unexpected(done.error());
  lampPlaces_ = input.lampPlaces;
  // A hora e o sorteio são para o shader do jogo.
  for (ShadowView& view : input.views) {
    view.data.time = input.frame.time;
    view.data.noise = input.frame.noise;
    if (view.kept) continue;
    view.data.curve = {input.frame.eye[0], input.frame.eye[1], input.frame.eye[2], input.frame.bend};
  }
  for (std::size_t i = 0; i < sunViews_.size(); ++i) sunViews_.at(i) = input.views.at(i).data;
  const auto load = [this](const std::string& name) { return assets_.texture(name, Meaning::color); };
  if (auto done = sortVeils(scene, load, slack, input); !done) return std::unexpected(done.error());
  if (!before_ || input.views.size() <= cascades) lampShadows_.forget();
  lampShadows_.keep(input, cascades, drawn_, quick);
  if (!scene.seas.empty()) {
    if (!water_) return std::unexpected(Error{"falta wave.luau, com a forma da onda, na pasta do jogo"});
    if (auto done = water_->place(scene, input); !done) return std::unexpected(done.error());
  }
  setStages(scene, input);
  if (gpu_->traces() && options.quality.rays && options.show != Show::shapes &&
      (input.sharp || !input.pools.empty() || input.water)) {
    if (auto done = addRays(assets_, input); !done) return std::unexpected(done.error());
  }
  input.past = before_ ? before_->frame : PastFrame{.frame = input.frame, .water = input.water};
  if (input.water && input.past.water) alignWaves(*input.water, *input.past.water);
  return input;
}

SceneTextures Renderer::addScene(Graph& graph, const Scene& scene, FrameInput& input, Extent size,
                                 Extent inside, const ShadowMaps& maps, Show show) {
  if (show != Show::occlusion && show != Show::bounce) addRaise(graph, pipelines_.poses, input);
  std::optional<GraphTexture> waterShadow;
  if (input.water) waterShadow = addWaterShadow(graph, pipelines_.water.shadow, input);
  const DepthTextures depth = addDepth(graph, pipelines_.depth, input, inside);
  SurfaceReads from{.shadows = maps, .depth = depth.depth, .waterShadow = waterShadow, .occlusion = {}};
  if (scene.shade.occlusion > 0 || scene.shade.contact > 0) {
    from.occlusion = addOcclusion(graph, pipelines_.occlusion, input, scene.shade, depth, inside);
  }
  std::optional<GraphTexture> grid;
  if (input.frame.bounce > 0) {
    if (!input.gridKept) ++gridded_;
    const GridTextures blocks = gridTextures(graph, gridded_ % 2 == 0);
    // Depois de um corte não há luz guardada.
    const auto quarter = static_cast<std::uint32_t>(before_ && stirred_ < 0.5F ? gridded_ % 4 : 4);
    if (!input.gridKept) addBlocks(graph, pipelines_.bounce, input, blocks, maps, quarter);
    from.bounce =
        addBounce(graph, pipelines_.bounce, input, blocks, depth, {.whole = size, .inside = inside},
                  {.even = lit_ % 2 == 0, .fresh = input.past.grid.cells[0] <= 0 || litSize_ != size});
    litSize_ = size;
    ++lit_;
    grid = blocks.now;
    from.grid = grid;
  }
  if (show == Show::bounce && from.bounce) {
    return {.light = *from.bounce, .depth = depth.depth, .motion = depth.normals};
  }
  if (show == Show::occlusion && from.occlusion) {
    return {.light = *from.occlusion, .depth = depth.depth, .motion = depth.normals};
  }
  SceneTextures drawn = addSurfaces(graph, pipelines_.surfaces, input, inside, from);
  if (input.frame.dome != 0) addSky(graph, pipelines_.sky, input, drawn);
  if (input.mirrors && show != Show::shapes) {
    const GraphTexture seen = addMirrors(graph, pipelines_.mirrors, input, drawn, from, inside);
    if (show == Show::mirrors) return {.light = seen, .depth = depth.depth, .motion = drawn.motion};
  }
  const auto veils = [&](std::uint32_t stage, std::optional<GraphTexture> mist) {
    addVeils(graph, pipelines_.veils, input, stage, inside, drawn, maps, waterShadow, grid, mist);
  };
  if (waterShadow) veils(0, {});
  if (waterShadow) drawn = addWater(graph, pipelines_.water, input, inside, drawn, maps, *waterShadow, grid);
  std::optional<CloudNoise> clouds;
  // Os tufos levam 10 ms para nascer. Pedidos em todo quadro depois disso, eles ficam: quem entra em uma sala
  // e volta para o céu aberto não os refaz.
  const bool clouded = show != Show::shapes && input.frame.sheet[3] > 0;
  if (clouded || clouded_) {
    const CloudNoise noise = addCloudNoise(graph, pipelines_.clouds, !clouded_);
    if (clouded) clouds = noise;
    clouded_ = true;
  }
  if (!input.pools.empty() && show != Show::shapes) {
    for (std::uint32_t layer = 0; layer < input.poolLayers; ++layer) {
      veils(1 + layer, {});
      drawn = addPools(graph, pipelines_.pools, input, layer, inside, drawn, maps, grid,
                       clouds ? std::optional(clouds->weather) : std::nullopt);
    }
  }
  if (show != Show::shapes) {
    if (clouds) addClouds(graph, pipelines_.clouds, input, inside, drawn, *clouds);
    if (input.frame.shafts > 0) addShafts(graph, pipelines_.clouds.shafts, input, drawn);
  }
  std::optional<GraphTexture> mist;
  if (input.mist && show != Show::shapes) {
    turnMist(*input.mist, misted_);
    mist = addMistPasses(graph, pipelines_.mist, input, inside, drawn, maps, grid, misted_ % 2 == 0);
    ++misted_;
  }
  veils(Veil::last, mist);
  return drawn;
}

void Renderer::remember(const Scene& scene, const FrameInput& input) {
  Before now{.frame = {.frame = input.frame, .water = input.water},
             .view = scene.view,
             .looks = {},
             .light = lightOf(scene)};
  now.frame.grid = input.grid;
  now.frame.mist = input.mist;
  // O rastro do quadro anterior não muda onde a água estava.
  if (now.frame.water) now.frame.water->wakes.clear();
  now.looks.reserve(scene.looks.size());
  for (const Look& look : scene.looks) now.looks.emplace(look.id.slot, look);
  before_ = std::move(now);
}

GraphTexture Renderer::addFinish(Graph& graph, const Scene& scene, Extent size, GraphTexture light,
                                 Finish finish) {
  finish.grade = scene.grade;
  finish.exposure = scene.view.exposure;
  finish.time = static_cast<float>(std::fmod(scene.seconds, 60));
  std::optional<MeanHistory> mean;
  if (finish.mode == ToneMode::final && scene.grade.adaptation > 0) {
    constexpr Extent one{.width = 1, .height = 1};
    const std::array<GraphTexture, 2> pair = {graph.kept("claridade par", one, Format::hdr),
                                              graph.kept("claridade ímpar", one, Format::hdr)};
    // O olho leva cerca de meio segundo para se acostumar.
    const double went = std::max(scene.seconds - seconds_, 0.0);
    mean = {.past = pair.at((measured_ + 1) % 2),
            .kept = pair.at(measured_ % 2),
            .part = measured_ == 0 || !before_ ? 1 : static_cast<float>(1 - std::exp(-went * 2.5))};
    finish.mean = mean->kept;
  }
  measured_ = mean ? measured_ + 1 : 0;
  seconds_ = scene.seconds;
  if (finish.mode == ToneMode::final && (mean || scene.grade.bloom > 0)) {
    finish.bloom = addBloom(graph, pipelines_.bloom, size, light, mean);
  }
  return addTones(graph, pipelines_.tones, size, light, finish);
}

GraphTexture Renderer::addSum(Graph& graph, const FrameInput& input, const SceneTextures& drawn, Extent size,
                              std::array<float, 2> jitter, bool fresh) {
  const std::array<GraphTexture, 2> pair = {graph.kept("soma par", size, Format::hdr),
                                            graph.kept("soma ímpar", size, Format::hdr)};
  const std::array<GraphTexture, 2> aheads = {graph.kept("distância par", size, Format::hdr),
                                              graph.kept("distância ímpar", size, Format::hdr)};
  const GraphTexture source = pair.at(drawn_ % 2);
  addTemporal(graph, pipelines_.temporal, input, drawn,
              {.past = pair.at((drawn_ + 1) % 2),
               .kept = source,
               .pastAhead = aheads.at((drawn_ + 1) % 2),
               .keptAhead = aheads.at(drawn_ % 2),
               .jitter = jitter,
               .fresh = size_ != size || fresh});
  size_ = size;
  ++drawn_;
  return source;
}

Result<GraphTexture> Renderer::addOwnScreen(Graph& graph, const ScreenLook& look, const FrameInput& input,
                                            Extent size, GraphTexture image, GraphTexture depth) {
  if (look.shader.empty()) return image;
  const auto pipeline = customs_.screen(look.shader);
  if (!pipeline) return std::unexpected(pipeline.error());
  return addScreen(graph, *pipeline, input, size, image, depth, look);
}

Result<Scene> Renderer::see(const World& world, const Followed& followed, const DrawOptions& options) {
  {
    const Meter::Lap lap(meter_, "arquivos para a placa");
    if (auto done = assets_.settle(); !done) return std::unexpected(done.error());
  }
  const Meter::Lap lap(meter_, "leitura do estado");
  std::optional<Scene> known;
  if (options.steady) known = timeline_.again(world.frame(), options.part);
  if (!known) {
    auto latest = readScene(world, followed);
    if (!latest) return latest;
    known = timeline_.at(*std::move(latest), world.frame(), options.part);
  }
  Scene scene = *std::move(known);
  ease(options.quality, scene);
  return scene;
}

bool Renderer::rests(const World& world, Extent window, const DrawOptions& options) {
  // Quantos quadros a luz e o antisserrilhado levam para assentar.
  constexpr unsigned settled = 40;
  // Outra cena, com a câmera em outro lugar, precisa aparecer.
  constexpr float elsewhere = 2;
  const Vec3 eye = stateField<Vec3>(world, "eye");
  const bool same =
      still_.window == window && still_.quality == options.quality && length(eye - still_.eye) < elsewhere;
  if (!same) still_.eye = eye;
  still_.window = window;
  still_.quality = options.quality;
  still_.frames = same && stateField<bool>(world, "sceneStill") ? still_.frames + 1 : 0;
  still_.held = still_.frames > settled && !still_.image.empty();
  return still_.held;
}

Result<void> Renderer::release() {
  for (const OverlayImage image : std::exchange(dropped_, {})) {
    if (auto done = gpu_->release(TextureId{image.number}); !done) return done;
  }
  return {};
}

// A interface por cima da imagem, e as duas na janela.
Result<void> Renderer::finish(Graph& graph, std::optional<GraphTexture> image, Extent window,
                              const DrawOptions& options, Image* capture) {
  if (image && options.overlay != nullptr && !options.overlay->orders.empty())
    image = addOverlay(graph, pipelines_.overlay, window, *image, *options.overlay);
  return gpu_->draw(graph, image, capture);
}

namespace {

Extent scaled(Extent size, float scale) {
  const auto part = [scale](std::uint32_t side) {
    return std::max(static_cast<std::uint32_t>(std::lround(static_cast<float>(side) * scale)), 1U);
  };
  return {.width = part(size.width), .height = part(size.height)};
}

// A primeira imagem não tem passado: já nasce somando oito desvios. Em um corte no meio da partida, oito
// imagens de uma vez seriam um tranco, e os quadros seguintes completam a soma antes que alguém note.
int fromNothing(bool playing) { return playing ? 2 : 8; }

// O obturador conta em passos, não em quadros da tela: a 180 Hz o rastro é o mesmo que a 60.
float steps(float went) { return std::clamp(1 / (60 * std::max(went, 1e-3F)), 0.25F, 4.0F); }

}  // namespace

Result<void> Renderer::draw(const World& world, const Followed& followed, Extent window,
                            const DrawOptions& options, Image* capture) {
  const bool resumed = still_.held;
  if (rests(world, window, options)) {
    Graph graph;
    graph.hold();
    const GraphTexture image = graph.kept(still_.image, still_.size, Format::color);
    if (auto done = finish(graph, image, window, options, capture); !done) return done;
    return release();
  }
  auto read = see(world, followed, options);
  if (!read) return std::unexpected(read.error());
  Scene& scene = *read;
  const std::uint32_t square = enlarge(scene.view, window);
  roundOff(scene);
  const Extent size{.width = (window.width + square - 1) / square,
                    .height = (window.height + square - 1) / square};
  const bool cut = before_ && jumped(before_->view, scene.view);
  if (cut) before_.reset();
  const bool smooth = scene.view.antialias && options.show != Show::shadows &&
                      options.show != Show::occlusion && options.show != Show::bounce;
  const float scale = smooth ? options.quality.scale : 1;
  const Extent inside = scaled(size, scale);
  const int times = !smooth || before_ ? 1 : fromNothing(cut && capture == nullptr);
  auto input = [&] {
    const Meter::Lap lap(meter_, "preparo");
    return prepare(scene, size, options);
  }();
  if (!input) return std::unexpected(input.error());
  if (!before_ || !input->mist) misted_ = 0;

  for (int left = times; left > 0; --left) {
    Graph graph;
    const ShadowMaps maps = addShadows(graph, pipelines_.shadows, *input);
    GraphTexture source = maps.sun;
    ToneMode mode = ToneMode::depth;
    std::optional<GraphTexture> seen;  // a distância de cada ponto
    if (options.show != Show::shadows) {
      const std::array<float, 2> jitter = smooth ? jitterAt(drawn_, scale) : std::array<float, 2>{};
      input->frame.jitter = {2 * jitter[0] / static_cast<float>(inside.width),
                             -2 * jitter[1] / static_cast<float>(inside.height)};
      input->frame.turn = smooth ? static_cast<float>(drawn_ % 64) : 0;
      const SceneTextures drawn = addScene(graph, scene, *input, size, inside, maps, options.show);
      source = drawn.light;
      seen = drawn.depth;
      if (smooth) {
        source = addSum(graph, *input, drawn, size, jitter, cut && left == times);
      }
      // Ao voltar de uma parada, tudo andou de uma vez: borraria a tela inteira.
      if (left == 1 && scene.lens.motion > 0 && before_ && !resumed && options.show == Show::tones) {
        const float open = scene.lens.motion * steps(input->frame.time - before_->frame.frame.time);
        source = addShutter(graph, pipelines_.shutter, *input, size, inside, source, drawn, open);
      }
      if (left == 1 && scene.lens.blur > 0 && options.show == Show::tones) {
        source = addFocus(graph, pipelines_.focus, *input, size, source, drawn, scene.lens);
      }
      if (options.show == Show::surfaces || options.show == Show::bounce || options.show == Show::mirrors)
        mode = ToneMode::light;
      if (options.show == Show::tones || options.show == Show::shapes) mode = ToneMode::final;
    }
    if (!smooth) size_ = {};
    std::optional<GraphTexture> out;
    if (left == 1) {
      out = addFinish(graph, scene, size, source, {.mode = mode, .crisping = smooth ? crisping : 0});
      if (seen && mode == ToneMode::final) {
        auto own = addOwnScreen(graph, scene.screen, *input, size, *out, *seen);
        if (!own) return std::unexpected(own.error());
        out = *own;
      }
      if (square > 1) out = addEnlarged(graph, pipelines_.tones, window, *out, square);
      still_.image = graph.images()[out->index].name;
      still_.size = graph.images()[out->index].extent;
    }
    if (auto done = finish(graph, out, window, options, left == 1 ? capture : nullptr); !done) return done;
    input->past.grid = input->grid;
    input->past.mist = input->mist;
  }
  remember(scene, *input);
  return release();
}

}  // namespace adam
