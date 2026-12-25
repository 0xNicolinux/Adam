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
#include "render/water.hpp"

namespace adam {
namespace {

constexpr float near = 0.05F;
constexpr float reach = 1000;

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
                           .color = Format::hdr,
                           .depth = Format::depth};
  const PipelineSpec sky{.code = dome,
                         .vertex = "domeVertex",
                         .fragment = "domeFragment",
                         .color = Format::hdr,
                         .depth = Format::depth};
  Result<void> done =
      add(renderer.shadows_,
          {.code = shadows, .vertex = "shadowVertex", .fragment = "shadowFragment", .depth = Format::depth});
  if (done) done = add(renderer.surfaces_, scene);
  if (done) done = add(renderer.sky_, sky);
  if (done) {
    done = add(renderer.tones_,
               {.code = tones, .vertex = "toneVertex", .fragment = "toneFragment", .color = Format::color});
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
    spec.color = Format::hdr;
    spec.vertex = "underVertex";
    spec.fragment = "underFragment";
    if (done) done = add(renderer.waterPasses_.under, spec);
    spec.vertex = "waterVertex";
    spec.fragment = "waterFragment";
    if (done) done = add(renderer.waterPasses_.water, spec);
    spec.vertex = "sprayVertex";
    spec.fragment = "sprayFragment";
    spec.blend = true;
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

Result<TextureId> Renderer::texture(const std::string& name) {
  if (name.empty()) return TextureId{};
  const auto known = textures_.find(name);
  if (known != textures_.end()) return known->second;
  const auto file = read_(name);
  if (!file) return std::unexpected(file.error());
  const auto image = readPng(std::as_bytes(std::span(*file)));
  if (!image) return std::unexpected(Error{image.error().message, name});
  const auto loaded = gpu_->texture(*image);
  if (loaded) textures_.emplace(name, *loaded);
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
    const auto image = texture(look->image);
    if (!image) return std::unexpected(image.error());
    const auto relief = texture(look->relief);
    if (!relief) return std::unexpected(relief.error());
    input.instances.push_back({.rows = placement(look->at, look->turn, look->scale),
                               .tint = look->tint,
                               .glow = look->glow,
                               .image = image->index,
                               .relief = relief->index});
    ++input.batches.back().count;
  }
  return {};
}

Result<void> Renderer::draw(const World& world, Extent size, Show show, Image* capture) {
  const auto scene = readScene(world);
  if (!scene) return std::unexpected(scene.error());
  FrameInput input;
  input.frame.clip = cameraMatrix(scene->view, size);
  input.frame.sunFrom = wide(scene->sky.sunFrom);
  input.frame.sunLight = wide(scene->sky.sunLight);
  input.frame.skyLight = wide(scene->sky.skyLight);
  input.frame.groundLight = wide(scene->sky.groundLight);
  input.backdrop = scene->sky.backdrop;
  input.frame.backdrop = wide(scene->sky.backdrop);
  input.frame.zenith = wide(scene->sky.zenith, scene->sky.clouds);
  input.frame.dome = scene->sky.dome ? 1 : 0;
  input.frame.shapes = show == Show::shapes ? 1 : 0;
  // Volta a zero a cada hora: um número grande demais perderia os centésimos.
  input.frame.time = static_cast<float>(std::fmod(scene->seconds, 3600));
  addCamera(scene->view, size, input.frame);
  if (auto done = addLooks(*scene, input); !done) return done;
  if (auto done = addLights(*scene, input); !done) return done;
  if (scene->sea) {
    if (!water_) return std::unexpected(Error{"falta wave.luau, com a forma da onda, na pasta do jogo"});
    water_->place(*scene, *scene->sea, input);
  }

  Graph graph;
  const GraphTexture atlas = addShadows(graph, shadows_, input);
  GraphTexture source = atlas;
  ToneMode mode = ToneMode::depth;
  if (show != Show::shadows) {
    std::optional<GraphTexture> waterShadow;
    if (input.water) waterShadow = addWaterShadow(graph, waterPasses_.shadow, input);
    const SceneTextures drawn = addSurfaces(graph, surfaces_, input, size, atlas, waterShadow);
    if (scene->sky.dome) addSky(graph, sky_, input, drawn);
    source = drawn.light;
    if (waterShadow) source = addWater(graph, waterPasses_, input, size, drawn, atlas, *waterShadow);
    mode = show == Show::surfaces ? ToneMode::light : ToneMode::final;
  }
  const GraphTexture out = addTones(graph, tones_, size, source, mode, scene->view.exposure);
  return gpu_->draw(graph, out, capture);
}

}  // namespace adam
