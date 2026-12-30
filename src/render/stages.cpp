#include "render/stages.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "estado/schema.hpp"
#include "estado/space.hpp"
#include "estado/wave.hpp"
#include "render/curve.hpp"
#include "render/frame_data.hpp"
#include "render/matrix.hpp"
#include "render/scene.hpp"

namespace adam {
namespace {

constexpr std::uint32_t mostLayers = 4;  // cada uma copia a tela inteira

struct Patch {
  float left = 1, bottom = 1, right = -1, top = -1;
  [[nodiscard]] bool touches(const Patch& other) const {
    return left < other.right && other.left < right && bottom < other.top && other.bottom < top;
  }
};

// O pedaço da tela em que a caixa de uma água cabe.
Patch patchOf(const Matrix& clip, const Curve& curve, const PoolData& pool) {
  Patch out;
  for (unsigned i = 0; i < 8; ++i) {
    const float x = (i & 1U) != 0 ? pool.half.x : -pool.half.x;
    const float y = (i & 2U) != 0 ? pool.top : -pool.half.y;
    const float z = (i & 4U) != 0 ? pool.half.z : -pool.half.z;
    const Vec3 p = curve.rounded(pool.at + pool.right * x + pool.up * y + pool.forward * z);
    const auto row = [&](std::size_t r) {
      return (clip[r][0] * p.x) + (clip[r][1] * p.y) + (clip[r][2] * p.z) + clip[r][3];
    };
    const float w = row(3);
    if (w < 0.05F) return {.left = -1, .bottom = -1, .right = 1, .top = 1};  // a câmera está perto ou dentro
    out.left = std::min(out.left, row(0) / w);
    out.right = std::max(out.right, row(0) / w);
    out.bottom = std::min(out.bottom, row(1) / w);
    out.top = std::max(out.top, row(1) / w);
  }
  return out;
}

// A linha da câmera até at entra na caixa da água, ou acaba dentro dela.
bool crosses(const PoolData& pool, Vec3 eye, Vec3 at) {
  const Vec3 path = at - eye;
  const Vec3 from = eye - pool.at;
  float first = 0;
  float last = 1;
  const auto cut = [&](Vec3 axis, float low, float high) {
    const float start = dot(from, axis);
    const float way = dot(path, axis);
    if (std::abs(way) < 1e-6F) {
      if (start < low || start > high) last = -1;
      return;
    }
    const float a = (low - start) / way;
    const float b = (high - start) / way;
    first = std::max(first, std::min(a, b));
    last = std::min(last, std::max(a, b));
  };
  cut(pool.right, -pool.half.x, pool.half.x);
  cut(pool.up, -pool.half.y, 0);
  cut(pool.forward, -pool.half.z, pool.half.z);
  return first < last;
}

// Mais de deep metros abaixo da superfície, contados para dentro da água.
bool underSea(const std::vector<Wave>& sea, Vec3 at, float deep = 0) {
  for (const Wave& wave : sea) {
    const Vec3 there = wave.toSea(at);
    if (there.z < wave.low || there.z >= wave.high) continue;
    const WavePoint skin = wavePoint(wave, waveNear(wave, at, std::nullopt), there.x);
    return dot(skin.at - at, skin.normal) > deep;
  }
  return false;
}

// As partículas nasceram dentro da água? A onda anda: o borrifo solto na superfície dela logo fica para trás,
// onde ela já passou por cima, e continua sendo do ar.
bool bornUnderSea(const std::vector<Wave>& sea, const EmitterData& emitter) {
  const float unborn = static_cast<float>(std::max(emitter.newest - emitter.last, 0)) / emitter.rate;
  const float age = emitter.phase + unborn;
  std::vector<Wave> then = sea;
  for (Wave& wave : then) {
    const auto went = static_cast<float>(wave.travel * age);
    wave.at.z -= went;
    wave.low -= went;
    wave.high -= went;
    wave.age -= wave.aging * age;
  }
  constexpr float deep = 0.15F;  // quem respinga na superfície nasce um pouco para dentro dela
  return underSea(then, emitter.at - emitter.drift * age, deep);
}

}  // namespace

void setStages(const Scene& scene, FrameInput& input) {
  const Curve curve = curveOf(input.frame);
  std::vector<Patch> patches;
  input.poolLayers = 0;
  for (std::size_t i = 0; i < input.pools.size(); ++i) {
    patches.push_back(patchOf(input.frame.clip, curve, input.pools[i].data));
    std::uint32_t layer = 0;
    for (std::size_t j = 0; j < i; ++j) {
      if (patches[i].touches(patches[j])) layer = std::max(layer, input.pools[j].layer + 1);
    }
    input.pools[i].layer = std::min(layer, mostLayers - 1);
    input.poolLayers = std::max(input.poolLayers, input.pools[i].layer + 1);
  }
  const std::vector<Wave> none;
  const std::vector<Wave>& sea = input.water ? input.water->sea : none;
  const bool sunk = underSea(sea, scene.view.eye);
  for (Veil& veil : input.veils) {
    veil.stage = Veil::last;
    // Sem perspectiva, cada ponto é visto de um lugar da tela, e não do meio dela.
    const Vec3 ahead = normalized(scene.view.toward - scene.view.eye);
    const Vec3 eye =
        scene.view.lens > 0 ? scene.view.eye : veil.at - ahead * dot(veil.at - scene.view.eye, ahead);
    for (const PoolInput& pool : input.pools) {
      if (crosses(pool.data, eye, curve.unrounded(veil.at)))
        veil.stage = std::min(veil.stage, 1 + pool.layer);
    }
    if (sea.empty()) continue;
    const bool inside =
        veil.object ? underSea(sea, veil.at) : bornUnderSea(sea, input.emitters[veil.emitter]);
    if (sunk || inside) veil.stage = 0;
  }
}

}  // namespace adam
