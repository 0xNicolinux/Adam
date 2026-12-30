#include "render/stir.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "estado/schema.hpp"
#include "render/looks.hpp"
#include "render/matrix.hpp"
#include "render/scene.hpp"

namespace adam {
namespace {

// Quanto da luz pode mudar de um quadro ao outro sem ser de repente: a chama que treme fica abaixo.
constexpr float suddenly = 0.3F;
// O tamanho de algo na vista, em relação à distância, para a sombra dele no ambiente contar.
constexpr float large = 0.12F;

float shown(const Scene& scene, Vec3 at, Vec3 light) {
  const Vec3 away = at - scene.view.toward;
  return length(light) / std::max(dot(away, away), 1.0F);
}

// Só o que tapa a luz: um clarão ou um rastro transparente que surge não muda o que as coisas rebatem.
bool isLarge(const Scene& scene, const Look& look) {
  if (look.opacity < 1 || look.softEdge) return false;
  // Quem se mexe aos poucos pela cena, como partículas feitas de objetos, não conta.
  const float size = std::max({std::abs(look.scale.x), std::abs(look.scale.y), std::abs(look.scale.z)}) / 2;
  const float away = scene.view.lens > 0 ? length(look.at - scene.view.eye) : scene.view.span;
  return size > large * std::max(away - size, 0.1F);
}

}  // namespace

KnownLight lightOf(const Scene& scene) {
  KnownLight out{
      .sun = scene.sky.sunLight, .sky = scene.sky.skyLight, .ground = scene.sky.groundLight, .lamps = {}};
  out.lamps.reserve(scene.lamps.size());
  for (const Lamp& lamp : scene.lamps) out.lamps.emplace_back(lamp.id, lamp.light);
  return out;
}

bool stirred(const KnownLight& light, const KnownLooks& looks, const Scene& now) {
  const Sky& sky = now.sky;
  float change = length(sky.sunLight - light.sun) + length(sky.skyLight - light.sky) +
                 length(sky.groundLight - light.ground);
  float whole = std::max(length(sky.sunLight), length(light.sun)) +
                std::max(length(sky.skyLight), length(light.sky)) +
                std::max(length(sky.groundLight), length(light.ground));
  // As duas listas vêm em ordem de lugar. A que sumiu não tem mais onde: conta como se estivesse perto.
  std::size_t old = 0;
  for (const Lamp& lamp : now.lamps) {
    while (old < light.lamps.size() && light.lamps[old].first.slot < lamp.id.slot) {
      change += length(light.lamps[old++].second) / 4;
    }
    const bool known = old < light.lamps.size() && light.lamps[old].first == lamp.id;
    const Vec3 before = known ? light.lamps[old++].second : Vec3{};
    change += shown(now, lamp.at, lamp.light - before);
    whole += std::max(shown(now, lamp.at, lamp.light), shown(now, lamp.at, before));
  }
  for (; old < light.lamps.size(); ++old) change += length(light.lamps[old].second) / 4;
  if (change > suddenly * std::max(whole, 0.01F)) return true;
  std::size_t kept = 0;
  for (const Look& look : now.looks) {
    const auto known = looks.find(look.id.slot);
    if (known != looks.end() && known->second.id == look.id) {
      ++kept;
    } else if (isLarge(now, look)) {
      return true;
    }
  }
  if (kept == looks.size()) return false;
  std::vector<std::uint32_t> here;
  here.reserve(now.looks.size());
  for (const Look& look : now.looks) here.push_back(look.id.slot);
  std::ranges::sort(here);
  return std::ranges::any_of(looks, [&](const auto& known) {
    return isLarge(now, known.second) && !std::ranges::binary_search(here, known.first);
  });
}

}  // namespace adam
