#include "render/models.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string_view>
#include <utility>

#include "estado/model.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"

namespace adam {
namespace {

// Um quadrado de um metro, visto de frente por quem olha contra normal.
void addSquare(ModelPart& model, Vec3 center, Vec3 right, Vec3 up) {
  const auto first = static_cast<std::uint32_t>(model.vertices.size());
  const Vec3 normal = cross(right, up);
  for (const auto [u, v] : {std::pair{0.0F, 1.0F}, {1.0F, 1.0F}, {1.0F, 0.0F}, {0.0F, 0.0F}}) {
    model.vertices.push_back(
        {.at = center + right * (u - 0.5F) + up * (0.5F - v), .u = u, .normal = normal, .v = v});
  }
  for (const std::uint32_t i : {0U, 1U, 2U, 0U, 2U, 3U}) model.indices.push_back(first + i);
}

ModelPart box() {
  ModelPart model;
  const Vec3 x{1, 0, 0};
  const Vec3 y{0, 1, 0};
  const Vec3 z{0, 0, 1};
  addSquare(model, z * 0.5F, x, y);
  addSquare(model, z * -0.5F, x * -1, y);
  addSquare(model, x * 0.5F, z * -1, y);
  addSquare(model, x * -0.5F, z, y);
  addSquare(model, y * 0.5F, x, z * -1);
  addSquare(model, y * -0.5F, x, z);
  return model;
}

// Uma superfície de duas voltas: shape(u, v) dá o vértice, com u e v de 0 a 1.
template <class Shape>
ModelPart wrapped(std::uint32_t around, std::uint32_t across, Shape shape) {
  ModelPart model;
  for (std::uint32_t j = 0; j <= across; ++j) {
    for (std::uint32_t i = 0; i <= around; ++i) {
      model.vertices.push_back(shape(static_cast<float>(i) / static_cast<float>(around),
                                     static_cast<float>(j) / static_cast<float>(across)));
    }
  }
  const std::uint32_t line = around + 1;
  for (std::uint32_t j = 0; j < across; ++j) {
    for (std::uint32_t i = 0; i < around; ++i) {
      const std::uint32_t at = (j * line) + i;
      for (const std::uint32_t k : {at, at + line, at + line + 1, at, at + line + 1, at + 1}) {
        model.indices.push_back(k);
      }
    }
  }
  return model;
}

constexpr float turnOnce = 2 * std::numbers::pi_v<float>;

ModelPart sphere() {
  return wrapped(64, 32, [](float u, float v) {
    const float side = std::sin(v * turnOnce / 2);
    const Vec3 n{side * std::sin(u * turnOnce), std::cos(v * turnOnce / 2), side * std::cos(u * turnOnce)};
    return Vertex{.at = n * 0.5F, .u = u, .normal = n, .v = v};
  });
}

// Um sprite dividido em 48 por 48, para um shader do jogo ter onde dobrar.
ModelPart cloth() {
  return wrapped(48, 48, [](float u, float v) {
    return Vertex{.at = {u - 0.5F, 0.5F - v, 0}, .u = u, .normal = {0, 0, 1}, .v = v};
  });
}

ModelPart ring() {
  constexpr float thick = 0.14F;
  return wrapped(96, 32, [](float u, float v) {
    const Vec3 out{std::sin(u * turnOnce), std::cos(u * turnOnce), 0};
    const Vec3 n = out * std::cos(v * turnOnce) + Vec3{0, 0, 1} * std::sin(v * turnOnce);
    return Vertex{.at = out * (0.5F - thick) + n * thick, .u = u, .normal = n, .v = v};
  });
}

// Um corpo de revolução de pé: outline dá, de cima a baixo, o raio, a altura e para onde a borda olha.
struct Edge {
  float radius, height, out, up;
};
template <std::size_t count>
ModelPart turned(const std::array<Edge, count>& outline) {
  return wrapped(48, count - 1, [&](float u, float v) {
    const Edge& edge = outline[static_cast<std::size_t>(std::lround(v * static_cast<float>(count - 1)))];
    const Vec3 out{std::sin(u * turnOnce), 0, std::cos(u * turnOnce)};
    return Vertex{.at = out * edge.radius + Vec3{0, edge.height, 0},
                  .u = u,
                  .normal = out * edge.out + Vec3{0, edge.up, 0},
                  .v = v};
  });
}

ModelPart cylinder() {
  return turned<6>({{{0, 0.5F, 0, 1},
                     {0.5F, 0.5F, 0, 1},
                     {0.5F, 0.5F, 1, 0},
                     {0.5F, -0.5F, 1, 0},
                     {0.5F, -0.5F, 0, -1},
                     {0, -0.5F, 0, -1}}});
}

// Três vezes mais alta que larga: scale vezes 0.6 dá uma pessoa de 1,80 m.
ModelPart capsule() {
  constexpr std::size_t half = 13;
  std::array<Edge, half * 2> outline{};
  for (std::size_t i = 0; i < half; ++i) {
    const float angle = static_cast<float>(i) / static_cast<float>(half - 1) * turnOnce / 4;
    const float out = std::sin(angle);
    const float up = std::cos(angle);
    outline[i] = {.radius = out / 2, .height = 1 + (up / 2), .out = out, .up = up};
    outline[outline.size() - 1 - i] = {.radius = out / 2, .height = -1 - (up / 2), .out = out, .up = -up};
  }
  return turned(outline);
}

// A forma ramp da física: uma caixa cortada na diagonal, que sobe para +x.
ModelPart ramp() {
  ModelPart model;
  addSquare(model, {0, 0, 0}, {1, 1, 0}, {0, 0, -1});
  for (Vertex& vertex : model.vertices) vertex.normal = normalized(vertex.normal);
  addSquare(model, {0.5F, 0, 0}, {0, 0, -1}, {0, 1, 0});
  addSquare(model, {0, -0.5F, 0}, {1, 0, 0}, {0, 0, 1});
  for (const float side : {0.5F, -0.5F}) {
    const auto first = static_cast<std::uint32_t>(model.vertices.size());
    for (const auto [x, y] : {std::pair{-0.5F, -0.5F}, {0.5F, -0.5F}, {0.5F, 0.5F}}) {
      model.vertices.push_back(
          {.at = {x, y, side}, .u = x + 0.5F, .normal = {0, 0, side * 2}, .v = 0.5F - y});
    }
    const std::uint32_t turn = side > 0 ? 0 : 1;
    for (const std::uint32_t i : {0U, 1U + turn, 2U - turn}) model.indices.push_back(first + i);
  }
  return model;
}

}  // namespace

std::optional<ModelPart> builtInModel(std::string_view name) {
  if (name == "sprite") {
    ModelPart model;
    addSquare(model, {}, {1, 0, 0}, {0, 1, 0});
    return model;
  }
  if (name == "cloth") return cloth();
  if (name == "box") return box();
  if (name == "sphere") return sphere();
  if (name == "ring") return ring();
  if (name == "cylinder") return cylinder();
  if (name == "capsule") return capsule();
  if (name == "ramp") return ramp();
  return std::nullopt;
}

}  // namespace adam
