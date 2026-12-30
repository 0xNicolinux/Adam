#include "render/quality.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <string>
#include <string_view>

#include "base/error.hpp"
#include "estado/services.hpp"
#include "estado/world.hpp"
#include "render/scene.hpp"

namespace adam {
namespace {

constexpr std::array<std::string_view, 5> names{"minimum", "low", "medium", "high", "ultra"};
constexpr std::array<std::uint32_t, 4> shadowSides{1024, 2048, 4096, 6144};
constexpr std::array<float, 4> cloudCounts{14, 22, 32, 44};

void setShadows(Quality& to, std::size_t step) {
  to.shadowSide = shadowSides.at(step);
  to.contact = step > 1;
}
void setLight(Quality& to, std::size_t step) { to.occlusion = step > 0, to.bounce = step > 1; }

// Em cada linha, de cima para baixo: escala, sombras, nuvens, reflexos, luz e, juntos, os efeitos de câmera.
Quality make(float scale, std::array<std::size_t, 4> steps, bool bloom, bool camera) {
  Quality out;
  out.scale = scale;
  setShadows(out, steps[0]);
  out.cloudSteps = cloudCounts.at(steps[1]);
  out.rays = steps[2] > 0;
  setLight(out, steps[3]);
  out.bloom = bloom;
  out.motion = out.grain = out.shafts = camera;
  return out;
}

}  // namespace

Quality qualityOf(Preset level) {
  switch (level) {
    case Preset::minimum:
      return make(0.5F, {0, 0, 0, 0}, false, false);
    case Preset::low:
      return make(0.67F, {1, 0, 0, 1}, true, false);
    case Preset::medium:
      return make(0.83F, {1, 1, 0, 2}, true, true);
    case Preset::high:
      return make(1, {2, 2, 1, 2}, true, true);
    case Preset::ultra:
      return make(1, {3, 3, 1, 2}, true, true);
  }
  return {};
}

Result<Wanted> readQuality(const World& world, Preset automatic) {
  const std::string name = stateText(world, "graphics");
  Wanted out{.automatic = name == "auto", .quality = {}};
  const auto found = std::ranges::find(names, name);
  if (!out.automatic && found == names.end()) {
    return std::unexpected(
        Error{std::format("graphics é \"{}\"; vale auto, minimum, low, medium, high ou ultra", name)});
  }
  out.quality = qualityOf(out.automatic ? automatic : static_cast<Preset>(found - names.begin()));
  // O que a pessoa mudou à mão vale mais que a predefinição. Negativo: o dela.
  const auto step = [&world](std::string_view field, double most) {
    return std::min(stateField<double>(world, field), most);
  };
  if (const double scale = step("graphicsScale", 1); scale > 0)
    out.quality.scale = static_cast<float>(std::max(scale, 0.5));
  if (const double at = step("graphicsShadows", 3); at >= 0)
    setShadows(out.quality, static_cast<std::size_t>(at));
  if (const double at = step("graphicsClouds", 3); at >= 0)
    out.quality.cloudSteps = cloudCounts.at(static_cast<std::size_t>(at));
  if (const double at = step("graphicsLight", 2); at >= 0)
    setLight(out.quality, static_cast<std::size_t>(at));
  const auto turn = [&step](std::string_view field, bool& on) {
    if (const double at = step(field, 1); at >= 0) on = at >= 1;
  };
  turn("graphicsReflections", out.quality.rays);
  turn("graphicsMotion", out.quality.motion);
  turn("graphicsBloom", out.quality.bloom);
  turn("graphicsGrain", out.quality.grain);
  turn("graphicsShafts", out.quality.shafts);
  return out;
}

void ease(const Quality& quality, Scene& scene) {
  if (!quality.contact) scene.shade.contact = 0;
  if (!quality.occlusion) scene.shade.occlusion = 0;
  if (!quality.bounce) scene.shade.bounce = 0;
  if (!quality.motion) scene.lens.motion = 0;
  if (!quality.bloom) scene.grade.bloom = 0;
  if (!quality.grain) scene.grade.grain = 0;
  if (!quality.shafts) scene.sky.rays = 0;
}

}  // namespace adam
