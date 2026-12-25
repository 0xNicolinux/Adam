#include "render/renderer.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <numbers>
#include <optional>
#include <shaders/dome.hpp>
#include <shaders/shadows.hpp>
#include <shaders/surfaces.hpp>
#include <shaders/temporal.hpp>
#include <shaders/tones.hpp>
#include <shaders/water.hpp>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "base/error.hpp"
#include "base/image.hpp"
#include "base/png.hpp"
#include "estado/schema.hpp"
#include "estado/wave.hpp"
#include "estado/world.hpp"
#include "gpu/gpu.hpp"
#include "gpu/graph.hpp"
#include "gpu/types.hpp"
#include "render/frame_data.hpp"
#include "render/lights.hpp"
#include "render/matrix.hpp"
#include "render/models.hpp"
#include "render/passes/passes.hpp"
#include "render/scene.hpp"
#include "render/shrink.hpp"
#include "render/timeline.hpp"
#include "render/water.hpp"

namespace adam {
namespace {

constexpr float near = 0.05F;
constexpr float reach = 1000;
constexpr float crisping = 0.8F;

Matrix cameraMatrix(const View& view, Extent size) {
  const float aspect = static_cast<float>(size.width) / static_cast<float>(size.height);
  const Matrix camera = lookAt(view.eye, view.toward);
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
  const Matrix camera = lookAt(view.eye, view.toward);
  const auto row = [&](std::size_t i, float s) {
    return Vec3{camera[i][0] * s, camera[i][1] * s, camera[i][2] * s};
  };
  frame.eye = wide(view.eye, deep ? near : 0);
  frame.right = wide(row(0, half * aspect));
  frame.up = wide(row(1, half));
  frame.forward = wide(row(2, -1), reach);
}

}  // namespace

Result<Renderer> Renderer::open(Gpu& gpu, ReadAsset read, const WaveShape* wave) {
  Renderer renderer(gpu, std::move(read));
  const auto add = [&](PipelineId& target, const PipelineSpec& spec) -> Result<void> {
    const auto pipeline = gpu.pipeline(spec);
    if (!pipeline) return std::unexpected(pipeline.error());
    target = *pipeline;
    return {};
  };
  const PipelineSpec scene{.code = surfaces,
                           .vertex = "surfaceVertex",
                           .fragment = "surfaceFragment",
                           .colors = {Format::hdr, Format::motion},
                           .depth = Format::depth};
  const PipelineSpec sky{.code = dome,
                         .vertex = "domeVertex",
                         .fragment = "domeFragment",
                         .colors = {Format::hdr, Format::motion},
                         .depth = Format::depth};
  Result<void> done =
      add(renderer.shadows_,
          {.code = shadows, .vertex = "shadowVertex", .fragment = "shadowFragment", .depth = Format::depth});
  if (done) done = add(renderer.surfaces_, scene);
  if (done) done = add(renderer.sky_, sky);
  if (done) {
    done =
        add(renderer.tones_,
            {.code = tones, .vertex = "toneVertex", .fragment = "toneFragment", .colors = {Format::color}});
  }
  if (done) {
    done = add(renderer.temporal_, {.code = temporal,
                                    .vertex = "temporalVertex",
                                    .fragment = "temporalFragment",
                                    .colors = {Format::hdr}});
  }
  if (done && wave != nullptr) {
    auto mesh = WaterMesh::make(gpu, *wave);
    if (!mesh) return std::unexpected(mesh.error());
    renderer.water_ = *std::move(mesh);
    PipelineSpec spec{.code = water,
                      .vertex = "waterShadowVertex",
                      .fragment = "waterShadowFragment",
                      .depth = Format::depth};
    done = add(renderer.waterPasses_.shadow, spec);
    spec.colors = {Format::hdr, Format::motion};
    spec.vertex = "underVertex";
    spec.fragment = "underFragment";
    if (done) done = add(renderer.waterPasses_.under, spec);
    spec.vertex = "waterVertex";
    spec.fragment = "waterFragment";
    if (done) done = add(renderer.waterPasses_.water, spec);
    spec.vertex = "sprayVertex";
    spec.fragment = "sprayFragment";
    spec.blend = true;
    spec.paints = 1;
    if (done) done = add(renderer.waterPasses_.spray, spec);
  }
  if (!done) return std::unexpected(done.error());
  return renderer;
}

Result<const Renderer::LoadedModel*> Renderer::model(const std::string& name) {
  const auto known = models_.find(name);
  if (known != models_.end()) return &known->second;
  const auto shape = builtInModel(name);
  if (!shape) {
    return std::unexpected(
        Error{std::format("modelo desconhecido: {}. Há sprite, box, sphere e ring", name)});
  }
  const auto vertices = gpu_->buffer(std::as_bytes(std::span(shape->vertices)));
  if (!vertices) return std::unexpected(vertices.error());
  const auto indices = gpu_->buffer(std::as_bytes(std::span(shape->indices)));
  if (!indices) return std::unexpected(indices.error());
  const LoadedModel loaded{.vertices = *vertices,
                           .indices = *indices,
                           .indexCount = static_cast<std::uint32_t>(shape->indices.size())};
  return &models_.emplace(name, loaded).first->second;
}

Result<TextureId> Renderer::texture(const std::string& name, Meaning meaning) {
  if (name.empty()) return TextureId{};
  const auto known = textures_.find({name, meaning});
  if (known != textures_.end()) return known->second;
  const auto file = read_(name);
  if (!file) return std::unexpected(file.error());
  auto image = readPng(std::as_bytes(std::span(*file)));
  if (!image) return std::unexpected(Error{image.error().message, name});
  const auto loaded = gpu_->texture(shrink(*std::move(image), meaning));
  if (loaded) textures_.emplace(std::pair(name, meaning), *loaded);
  return loaded;
}

Result<void> Renderer::addLooks(const Scene& scene, FrameInput& input) {
  std::vector<const Look*> order;
  order.reserve(scene.looks.size());
  for (const Look& look : scene.looks) order.push_back(&look);
  std::ranges::stable_sort(order, {}, [](const Look* look) -> const std::string& { return look->model; });
  const std::string* current = nullptr;
  for (const Look* look : order) {
    if (current == nullptr || *current != look->model) {
      const auto loaded = model(look->model);
      if (!loaded) return std::unexpected(loaded.error());
      input.batches.push_back({.vertices = (*loaded)->vertices,
                               .indices = (*loaded)->indices,
                               .indexCount = (*loaded)->indexCount,
                               .first = static_cast<std::uint32_t>(input.instances.size())});
      current = &look->model;
    }
    const auto image = texture(look->image, Meaning::color);
    if (!image) return std::unexpected(image.error());
    const auto relief = texture(look->relief, Meaning::direction);
    if (!relief) return std::unexpected(relief.error());
    std::array<Row, 3> past = look->rows;
    if (before_) {
      const auto old = before_->looks.find(look->id.slot);
      if (old != before_->looks.end() && old->second.id == look->id && !jumped(old->second.at, look->at)) {
        past = old->second.rows;
      }
    }
    input.instances.push_back({.rows = look->rows,
                               .past = past,
                               .tint = look->tint,
                               .glow = look->glow,
                               .image = image->index,
                               .relief = relief->index});
    ++input.batches.back().count;
  }
  return {};
}

Result<FrameInput> Renderer::prepare(const Scene& scene, Extent size, Show show) {
  FrameInput input;
  input.frame.clip = cameraMatrix(scene.view, size);
  input.frame.sunFrom = wide(scene.sky.sunFrom);
  input.frame.sunLight = wide(scene.sky.sunLight);
  input.frame.skyLight = wide(scene.sky.skyLight);
  input.frame.groundLight = wide(scene.sky.groundLight);
  input.backdrop = scene.sky.backdrop;
  input.frame.backdrop = wide(scene.sky.backdrop);
  input.frame.zenith = wide(scene.sky.zenith, scene.sky.clouds);
  input.frame.dome = scene.sky.dome ? 1 : 0;
  input.frame.shapes = show == Show::shapes ? 1 : 0;
  // Volta a zero a cada hora: um número grande demais perderia os centésimos.
  input.frame.time = static_cast<float>(std::fmod(scene.seconds, 3600));
  addCamera(scene.view, size, input.frame);
  if (auto done = addLooks(scene, input); !done) return std::unexpected(done.error());
  if (auto done = addLights(scene, input); !done) return std::unexpected(done.error());
  if (scene.sea) {
    if (!water_) return std::unexpected(Error{"falta wave.luau, com a forma da onda, na pasta do jogo"});
    water_->place(scene, *scene.sea, input);
  }
  input.past = before_ ? before_->frame : PastFrame{.frame = input.frame, .water = input.water};
  return input;
}

SceneTextures Renderer::addScene(Graph& graph, const FrameInput& input, Extent inside, GraphTexture atlas) {
  std::optional<GraphTexture> waterShadow;
  if (input.water) waterShadow = addWaterShadow(graph, waterPasses_.shadow, input);
  const SceneTextures drawn = addSurfaces(graph, surfaces_, input, inside, atlas, waterShadow);
  if (input.frame.dome != 0) addSky(graph, sky_, input, drawn);
  if (!waterShadow) return drawn;
  return addWater(graph, waterPasses_, input, inside, drawn, atlas, *waterShadow);
}

void Renderer::remember(const Scene& scene, const FrameInput& input) {
  Before now{.frame = {.frame = input.frame, .water = input.water}, .view = scene.view, .looks = {}};
  // O rastro do quadro anterior não muda onde a água estava.
  if (now.frame.water) now.frame.water->wakes.clear();
  if (now.frame.water) now.frame.water->data.wakeCount = 0;
  now.looks.reserve(scene.looks.size());
  for (const Look& look : scene.looks) now.looks.emplace(look.id.slot, look);
  before_ = std::move(now);
}

Result<void> Renderer::draw(const World& world, Extent size, const DrawOptions& options, Image* capture) {
  auto latest = readScene(world);
  if (!latest) return std::unexpected(latest.error());
  const Scene scene = timeline_.at(*std::move(latest), world.frame(), options.part);
  const bool cut = before_ && jumped(before_->view, scene.view);
  if (cut) before_.reset();
  const bool smooth = scene.view.antialias && options.show != Show::shadows;
  const float scale = smooth ? options.scale : 1;
  const auto part = [scale](std::uint32_t side) {
    return std::max(static_cast<std::uint32_t>(std::lround(static_cast<float>(side) * scale)), 1U);
  };
  const Extent inside{.width = part(size.width), .height = part(size.height)};
  // A primeira imagem depois de um corte não tem passado: já nasce somando oito desvios.
  const int times = smooth && !before_ ? 8 : 1;
  auto input = prepare(scene, size, options.show);
  if (!input) return std::unexpected(input.error());

  for (int left = times; left > 0; --left) {
    Graph graph;
    const GraphTexture atlas = addShadows(graph, shadows_, *input);
    GraphTexture source = atlas;
    ToneMode mode = ToneMode::depth;
    if (options.show != Show::shadows) {
      const std::array<float, 2> jitter = smooth ? jitterAt(drawn_, scale) : std::array<float, 2>{};
      input->frame.jitter = {2 * jitter[0] / static_cast<float>(inside.width),
                             -2 * jitter[1] / static_cast<float>(inside.height)};
      const SceneTextures drawn = addScene(graph, *input, inside, atlas);
      source = drawn.light;
      if (smooth) {
        const std::array<GraphTexture, 2> pair = {graph.kept("soma par", size, Format::hdr),
                                                  graph.kept("soma ímpar", size, Format::hdr)};
        source = pair.at(drawn_ % 2);
        addTemporal(graph, temporal_, drawn,
                    {.past = pair.at((drawn_ + 1) % 2),
                     .kept = source,
                     .jitter = jitter,
                     .fresh = size_ != size || (cut && left == times)});
        size_ = size;
        ++drawn_;
      }
      mode = options.show == Show::surfaces ? ToneMode::light : ToneMode::final;
    }
    if (!smooth) size_ = {};
    std::optional<GraphTexture> out;
    if (left == 1)
      out = addTones(graph, tones_, size, source, mode, scene.view.exposure, smooth ? crisping : 0);
    if (auto done = gpu_->draw(graph, out, left == 1 ? capture : nullptr); !done) return done;
  }
  remember(scene, *input);
  return {};
}

}  // namespace adam
