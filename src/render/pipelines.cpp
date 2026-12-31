#include "render/pipelines.hpp"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <shaders/bloom.hpp>
#include <shaders/bounce.hpp>
#include <shaders/clouds.hpp>
#include <shaders/dome.hpp>
#include <shaders/filters.hpp>
#include <shaders/focus.hpp>
#include <shaders/mirrors.hpp>
#include <shaders/mirrors_rays.hpp>
#include <shaders/mists.hpp>
#include <shaders/occlusion.hpp>
#include <shaders/overlay.hpp>
#include <shaders/particles.hpp>
#include <shaders/pools.hpp>
#include <shaders/pools_rays.hpp>
#include <shaders/poses.hpp>
#include <shaders/shadows.hpp>
#include <shaders/shutter.hpp>
#include <shaders/surfaces.hpp>
#include <shaders/surfaces_rays.hpp>
#include <shaders/temporal.hpp>
#include <shaders/tones.hpp>
#include <shaders/veils.hpp>
#include <shaders/water.hpp>
#include <shaders/water_rays.hpp>
#include <span>
#include <utility>
#include <vector>

#include "base/error.hpp"
#include "gpu/gpu.hpp"
#include "gpu/types.hpp"
#include "render/frame_data.hpp"

namespace adam {
namespace {

using Wanted = std::vector<std::pair<PipelineId*, PipelineSpec>>;
using Code = std::span<const std::uint32_t>;

// As passadas que seguem raios têm duas versões: esta é a da placa que não sabe.
struct Reflecting {
  Code mirrors = ::mirrors, pools = ::pools, water = ::water, veils = ::surfaces;
};

void addAir(Pipelines& to, Wanted& list) {
  PipelineSpec spec{
      .code = clouds, .vertex = "cloudVertex", .fragment = "volumeFragment", .colors = {Format::color}};
  list.emplace_back(&to.clouds.volume, spec);
  spec.fragment = "weatherFragment";
  list.emplace_back(&to.clouds.weather, spec);
  spec.fragment = "cloudFragment";
  spec.colors = {Format::hdr, Format::motion};
  list.emplace_back(&to.clouds.march, spec);
  spec.fragment = "cloudMixFragment";
  spec.blend = true;
  list.emplace_back(&to.clouds.mix, spec);
  spec.fragment = "shaftFragment";
  spec.colors = {Format::hdr};
  list.emplace_back(&to.clouds.shafts, spec);
  spec = {
      .code = shutter, .vertex = "shutterVertex", .fragment = "largestFragment", .colors = {Format::motion}};
  list.emplace_back(&to.shutter.largest, spec);
  spec.fragment = "shutterFragment";
  spec.colors = {Format::hdr};
  list.emplace_back(&to.shutter.blur, spec);
}

// As que cobrem a tela inteira com um triângulo.
void addScreens(Pipelines& to, const Reflecting& code, Wanted& list) {
  const auto add = [&list](PipelineId& target, PipelineSpec spec) {
    list.emplace_back(&target, std::move(spec));
  };
  add(to.occlusion.trace, {.code = occlusion,
                           .vertex = "occlusionVertex",
                           .fragment = "occlusionFragment",
                           .colors = {Format::pair}});
  add(to.occlusion.calm,
      {.code = occlusion, .vertex = "occlusionVertex", .fragment = "calmFragment", .colors = {Format::pair}});
  add(to.bounce.light,
      {.code = bounce, .vertex = "lightVertex", .fragment = "lightFragment", .colors = {Format::hdr}});
  add(to.bounce.smooth,
      {.code = bounce, .vertex = "bounceVertex", .fragment = "smoothFragment", .colors = {Format::hdr}});
  add(to.bounce.gather, {.code = bounce,
                         .vertex = "bounceVertex",
                         .fragment = "gatherFragment",
                         .colors = {Format::hdr, Format::motion}});
  add(to.mirrors.trace, {.code = code.mirrors,
                         .vertex = "mirrorVertex",
                         .fragment = "mirrorFragment",
                         .colors = {Format::hdr}});
  add(to.mirrors.sum, {.code = code.mirrors,
                       .vertex = "mirrorVertex",
                       .fragment = "mirrorSumFragment",
                       .colors = {Format::hdr},
                       .blend = true});
  for (const auto& [target, fragment] :
       {std::pair{&to.mist.air, "mistFragment"}, {&to.mist.calm, "mistCalmFragment"}}) {
    add(*target, {.code = mists,
                  .vertex = "mistVertex",
                  .fragment = fragment,
                  .colors = {Format::hdr, Format::motion}});
  }
  add(to.mist.sum,
      {.code = mists, .vertex = "mistVertex", .fragment = "mistSumFragment", .colors = {Format::hdr}});
  add(to.mist.beams,
      {.code = mists, .vertex = "mistVertex", .fragment = "beamsFragment", .colors = {Format::hdr}});
  add(to.mist.mix, {.code = mists,
                    .vertex = "mistVertex",
                    .fragment = "mistMixFragment",
                    .colors = {Format::hdr},
                    .blend = true});
  add(to.temporal, {.code = temporal,
                    .vertex = "temporalVertex",
                    .fragment = "temporalFragment",
                    .colors = {Format::hdr, Format::hdr}});
  for (const auto& [target, fragment] : {std::pair{&to.bloom.down, "downFragment"},
                                         {&to.bloom.up, "upFragment"},
                                         {&to.bloom.mean, "meanFragment"}}) {
    add(*target, {.code = bloom, .vertex = "bloomVertex", .fragment = fragment, .colors = {Format::hdr}});
  }
  add(to.focus.ahead,
      {.code = focus, .vertex = "focusVertex", .fragment = "aheadFragment", .colors = {Format::motion}});
  add(to.focus.reach,
      {.code = focus, .vertex = "focusVertex", .fragment = "reachFragment", .colors = {Format::motion}});
  add(to.focus.spread,
      {.code = focus, .vertex = "focusVertex", .fragment = "spreadFragment", .colors = {Format::motion}});
  add(to.focus.halve,
      {.code = focus, .vertex = "focusVertex", .fragment = "halveFragment", .colors = {Format::hdr}});
  add(to.focus.halveAgain,
      {.code = focus, .vertex = "focusVertex", .fragment = "halveAgainFragment", .colors = {Format::hdr}});
  add(to.focus.blur,
      {.code = focus, .vertex = "focusVertex", .fragment = "focusFragment", .colors = {Format::hdr}});
  add(to.tones,
      {.code = tones, .vertex = "toneVertex", .fragment = "toneFragment", .colors = {Format::color}});
}

// As que desenham a cena.
void addSolids(Pipelines& to, const Reflecting& code, Wanted& list) {
  PipelineSpec scene{.code = dome,
                     .vertex = "domeVertex",
                     .fragment = "domeFragment",
                     .colors = {Format::hdr, Format::motion},
                     .depth = Format::depth};
  list.emplace_back(&to.sky, scene);
  scene.code = code.pools;
  scene.vertex = "poolCopyVertex";
  scene.fragment = "poolCopyFragment";
  list.emplace_back(&to.pools.copy, scene);
  scene.vertex = "poolVertex";
  scene.fragment = "poolFragment";
  list.emplace_back(&to.pools.pool, scene);
  list.emplace_back(&to.pools.open, scene);
  list.emplace_back(&to.shadows.particles, PipelineSpec{.code = particles,
                                                        .vertex = "particleShadowVertex",
                                                        .fragment = "particleShadowFragment",
                                                        .colors = {},
                                                        .depth = Format::depth});
  list.emplace_back(&to.veils.particles, PipelineSpec{.code = particles,
                                                      .vertex = "particleVertex",
                                                      .fragment = "particleFragment",
                                                      .colors = {Format::hdr, Format::motion},
                                                      .depth = {},
                                                      .blend = true});
  PipelineSpec coarse{
      .code = veils, .vertex = "veilsVertex", .fragment = "shrinkFragment", .colors = {Format::motion}};
  list.emplace_back(&to.veils.shrink, coarse);
  coarse.fragment = "mixFragment";
  coarse.colors = {Format::hdr, Format::motion};
  coarse.blend = true;
  list.emplace_back(&to.veils.mix, coarse);
}

void addInterface(Pipelines& to, Wanted& list) {
  PipelineSpec spec{.code = overlay,
                    .vertex = "overlayVertex",
                    .fragment = "overlayFragment",
                    .colors = {Format::color},
                    .depth = {},
                    .blend = true,
                    .fine = true};
  list.emplace_back(&to.overlay.draw, spec);
  spec.fragment = "maskFragment";
  spec.colors = {Format::pair};
  spec.blend = false;
  list.emplace_back(&to.overlay.mask, spec);
  spec.code = filters;
  spec.vertex = "filterVertex";
  spec.fragment = "filterFragment";
  spec.colors = {Format::color};
  list.emplace_back(&to.overlay.replace, spec);
  spec.blend = true;
  list.emplace_back(&to.overlay.compose, spec);
  spec.blend = false;
  spec.fine = false;
  list.emplace_back(&to.overlay.filter, spec);
}

void addWater(Pipelines& to, const Reflecting& code, Wanted& list) {
  PipelineSpec spec{.code = code.water,
                    .vertex = "waterShadowVertex",
                    .fragment = "waterShadowFragment",
                    .depth = Format::depth};
  list.emplace_back(&to.water.shadow, spec);
  spec.colors = {Format::hdr, Format::motion};
  spec.vertex = "underVertex";
  spec.fragment = "underFragment";
  list.emplace_back(&to.water.under, spec);
  spec.vertex = "waterVertex";
  spec.fragment = "waterFragment";
  list.emplace_back(&to.water.water, spec);
  spec.fragment = "waterNearestFragment";
  spec.colors = {};
  list.emplace_back(&to.water.nearest, spec);
  spec.fragment = "waterFadingFragment";
  spec.colors = {Format::hdr};
  spec.blend = true;
  list.emplace_back(&to.water.fading, spec);
  spec.vertex = "sprayVertex";
  spec.fragment = "sprayFragment";
  spec.depth = {};
  list.emplace_back(&to.water.spray, spec);
}

Result<void> makeAll(Gpu& gpu, const Wanted& list) {
  std::vector<PipelineSpec> specs;
  for (const auto& [target, spec] : list) specs.push_back(spec);
  const auto made = gpu.pipelines(specs);
  if (!made) return std::unexpected(made.error());
  for (std::size_t i = 0; i < list.size(); ++i) *list[i].first = (*made)[i];
  return {};
}

void addObjects(GamePipelines& out, const ObjectCode& code, Wanted& list) {
  const PipelineSpec depth{.code = code.surfaces,
                           .vertex = "surfaceVertex",
                           .fragment = "depthFragment",
                           .colors = {Format::motion},
                           .depth = Format::depth};
  PipelineSpec scene = depth;
  scene.fragment = "surfaceFragment";
  scene.colors = {Format::hdr, Format::motion, Format::motion, Format::color};
  scene.match = true;
  PipelineSpec veil = depth;
  if (!code.veils.empty()) veil.code = code.veils;
  veil.fragment = "veilFragment";
  veil.colors = {Format::hdr, Format::motion};
  veil.depth = {};
  veil.blend = true;
  const PipelineSpec shadow{.code = code.shadows,
                            .vertex = "shadowVertex",
                            .fragment = "shadowFragment",
                            .colors = {},
                            .depth = Format::depth};
  PipelineSpec solid = shadow;
  solid.fragment = nullptr;
  const PipelineSpec blocks{.code = code.blocks, .vertex = "blockVertex", .fragment = "blockFragment"};
  list.insert(list.end(), {{&out.depth, depth},
                           {&out.surfaces, scene},
                           {&out.veil, veil},
                           {&out.shadows, shadow},
                           {&out.solidShadows, solid},
                           {&out.blocks, blocks}});
}

}  // namespace

Result<GamePipelines> makeObjects(Gpu& gpu, const ObjectCode& code) {
  GamePipelines out;
  Wanted list;
  addObjects(out, code, list);
  if (auto done = makeAll(gpu, list); !done) return std::unexpected(done.error());
  return out;
}

Result<PipelineId> makeScreen(Gpu& gpu, std::span<const std::uint32_t> code) {
  PipelineId out;
  const PipelineSpec spec{.code = code,
                          .vertex = "screenVertex",
                          .fragment = "screenFragment",
                          .colors = {Format::color},
                          .depth = {}};
  if (auto done = makeAll(gpu, {{&out, spec}}); !done) return std::unexpected(done.error());
  return out;
}

Result<Pipelines> Pipelines::make(Gpu& gpu, bool withWater) {
  Pipelines out;
  Wanted list;
  Reflecting code;
  if (gpu.traces()) {
    code = {
        .mirrors = ::mirrors_rays, .pools = ::pools_rays, .water = ::water_rays, .veils = ::surfaces_rays};
    list.emplace_back(&out.poses,
                      PipelineSpec{.code = ::poses, .vertex = "poseVertex", .fragment = "poseFragment"});
  }
  addScreens(out, code, list);
  addAir(out, list);
  addSolids(out, code, list);
  addInterface(out, list);
  if (withWater) addWater(out, code, list);
  GamePipelines objects;
  addObjects(objects, {.surfaces = ::surfaces, .shadows = ::shadows, .blocks = ::bounce, .veils = code.veils},
             list);
  if (auto done = makeAll(gpu, list); !done) return std::unexpected(done.error());
  out.shadows.object = objects.shadows;
  out.shadows.solid = objects.solidShadows;
  out.depth = objects.depth;
  out.surfaces = objects.surfaces;
  out.bounce.blocks = objects.blocks;
  out.veils.object = objects.veil;
  return out;
}

}  // namespace adam
