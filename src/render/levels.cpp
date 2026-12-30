#include "render/levels.hpp"

#include <meshoptimizer.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "estado/model.hpp"

namespace adam {
namespace {

// Uma malha com menos triângulos que isto já é barata.
constexpr std::size_t enough = std::size_t{3} * 200;
constexpr std::size_t most = 6;
// Mais longe que isto da forma inteira, ela já seria outra coisa.
constexpr float worst = 0.1F;

// Somar serve porque cada opção é um bit só.
constexpr unsigned int options = static_cast<unsigned int>(meshopt_SimplifyLockBorder) +
                                 meshopt_SimplifyPermissive + meshopt_SimplifyErrorClamped;

}  // namespace

Levels simplified(const ModelPart& part, float radius) {
  const std::size_t vertices = part.vertices.size();
  Levels out{.indices = std::vector<std::uint32_t>(part.indices.size()), .all = {}};
  meshopt_optimizeVertexCache(out.indices.data(), part.indices.data(), part.indices.size(), vertices);
  out.all.push_back({.first = 0, .count = static_cast<std::uint32_t>(part.indices.size())});
  if (part.indices.size() <= enough || radius <= 0) return out;
  const float* const places = &part.vertices.front().at.x;
  const float scale = meshopt_simplifyScale(places, vertices, sizeof(Vertex)) / radius;
  // Para onde a superfície olha e onde a imagem cai também contam, e não só a forma.
  static_assert(offsetof(Vertex, v) - offsetof(Vertex, u) == 4 * sizeof(float));
  constexpr std::array<float, 5> weights = {0.5F, 1.5F, 1.5F, 1.5F, 0.5F};
  // Uma quina viva pode sumir de longe; uma emenda da imagem, não.
  std::vector<unsigned int> same(vertices);
  meshopt_generatePositionRemap(same.data(), places, vertices, sizeof(Vertex));
  std::vector<unsigned char> kept(vertices);
  for (std::size_t i = 0; i < vertices; ++i) {
    const Vertex& one = part.vertices[i];
    const Vertex& other = part.vertices[same[i]];
    if (one.u != other.u || one.v != other.v) kept[i] = kept[same[i]] = meshopt_SimplifyVertex_Protect;
  }
  const std::vector<std::uint32_t> full = out.indices;
  std::vector<std::uint32_t> lighter(full.size());
  std::size_t last = full.size();
  while (out.all.size() < most && last > enough) {
    float error = 0;
    // Sempre a partir da inteira, para o erro não se somar. As beiradas ficam: a malha vizinha encosta nelas.
    const std::size_t count = meshopt_simplifyWithAttributes(
        lighter.data(), full.data(), full.size(), places, vertices, sizeof(Vertex), &part.vertices.front().u,
        sizeof(Vertex), weights.data(), weights.size(), kept.data(), last / 6 * 3, worst / scale, options,
        &error);
    // Não vale guardar uma versão quase igual à anterior.
    if (count == 0 || count * 5 > last * 4) break;
    const std::size_t first = out.indices.size();
    out.indices.resize(first + count);
    meshopt_optimizeVertexCache(&out.indices[first], lighter.data(), count, vertices);
    out.all.push_back({.first = static_cast<std::uint32_t>(first),
                       .count = static_cast<std::uint32_t>(count),
                       .error = std::max(error * scale, out.all.back().error)});
    last = count;
  }
  return out;
}

const Level& levelWithin(std::span<const Level> levels, std::uint32_t triangles) {
  for (const Level& level : levels) {
    if (level.count / 3 <= triangles) return level;
  }
  return levels.back();
}

}  // namespace adam
