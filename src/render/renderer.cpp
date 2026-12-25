#include "render/renderer.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include <cstdint>
#include <expected>
#include <format>
#include <numbers>
#include <shaders/shadows.hpp>
#include <shaders/surfaces.hpp>
#include <shaders/tones.hpp>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "base/error.hpp"
#include "base/image.hpp"
#include "base/png.hpp"
#include "estado/schema.hpp"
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

namespace adam {
namespace {

Matrix cameraMatrix(const View& view, Extent size) {
  constexpr float near = 0.05F;
  const float aspect = static_cast<float>(size.width) / static_cast<float>(size.height);
  const Matrix camera = lookAt(view.eye, view.toward);
  if (view.lens > 0) {
    const float scale = 1 / std::tan(view.lens * std::numbers::pi_v<float> / 360);
    return perspective(scale / aspect, scale, near) * camera;
  }
  // Sem perspectiva não há "perto": o que está atrás da câmera também conta, até um limite.
  constexpr float reach = 1000;
  return parallel(view.span * aspect / 2, view.span / 2, -reach, reach) * camera;
}

std::array<float, 4> wide(Vec3 v) { return {v.x, v.y, v.z, 0}; }

}  // namespace

Result<Renderer> Renderer::open(Gpu& gpu, ReadAsset read) {
  Renderer renderer(gpu, std::move(read));
  const std::array<std::pair<PipelineId*, PipelineSpec>, 3> specs = {{
      {&renderer.shadows_,
       {.code = shadows, .vertex = "shadowVertex", .fragment = "shadowFragment", .depth = Format::depth}},
      {&renderer.surfaces_,
       {.code = surfaces,
        .vertex = "surfaceVertex",
        .fragment = "surfaceFragment",
        .color = Format::hdr,
        .depth = Format::depth}},
      {&renderer.tones_,
       {.code = tones, .vertex = "toneVertex", .fragment = "toneFragment", .color = Format::color}},
  }};
  for (const auto& [target, spec] : specs) {
    const auto pipeline = gpu.pipeline(spec);
    if (!pipeline) return std::unexpected(pipeline.error());
    *target = *pipeline;
  }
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
  if (auto done = addLooks(*scene, input); !done) return done;
  if (auto done = addLights(*scene, input); !done) return done;

  Graph graph;
  const GraphTexture atlas = addShadows(graph, shadows_, input);
  GraphTexture source = atlas;
  ToneMode mode = ToneMode::depth;
  if (show != Show::shadows) {
    source = addSurfaces(graph, surfaces_, input, size, atlas);
    mode = show == Show::tones ? ToneMode::final : ToneMode::light;
  }
  const GraphTexture out = addTones(graph, tones_, size, source, mode, scene->view.exposure);
  return gpu_->draw(graph, out, capture);
}

}  // namespace adam
