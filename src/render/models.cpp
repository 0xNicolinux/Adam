#include "render/models.hpp"

#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string_view>
#include <utility>

#include "estado/schema.hpp"
#include "render/matrix.hpp"

namespace adam {
namespace {

// Um quadrado de um metro, visto de frente por quem olha contra normal.
void addSquare(Model& model, Vec3 center, Vec3 right, Vec3 up) {
  const auto first = static_cast<std::uint32_t>(model.vertices.size());
  const Vec3 normal = cross(right, up);
  for (const auto [u, v] : {std::pair{0.0F, 1.0F}, {1.0F, 1.0F}, {1.0F, 0.0F}, {0.0F, 0.0F}}) {
    model.vertices.push_back(
        {.at = center + right * (u - 0.5F) + up * (0.5F - v), .u = u, .normal = normal, .v = v});
  }
  for (const std::uint32_t i : {0U, 1U, 2U, 0U, 2U, 3U}) model.indices.push_back(first + i);
}

Model box() {
  Model model;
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
Model wrapped(std::uint32_t around, std::uint32_t across, Shape shape) {
  Model model;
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

Model sphere() {
  return wrapped(64, 32, [](float u, float v) {
    const float side = std::sin(v * turnOnce / 2);
    const Vec3 n{side * std::sin(u * turnOnce), std::cos(v * turnOnce / 2), side * std::cos(u * turnOnce)};
    return Vertex{.at = n * 0.5F, .u = u, .normal = n, .v = v};
  });
}

Model ring() {
  constexpr float thick = 0.14F;
  return wrapped(96, 32, [](float u, float v) {
    const Vec3 out{std::sin(u * turnOnce), std::cos(u * turnOnce), 0};
    const Vec3 n = out * std::cos(v * turnOnce) + Vec3{0, 0, 1} * std::sin(v * turnOnce);
    return Vertex{.at = out * (0.5F - thick) + n * thick, .u = u, .normal = n, .v = v};
  });
}

}  // namespace

std::optional<Model> builtInModel(std::string_view name) {
  if (name == "sprite") {
    Model model;
    addSquare(model, {}, {1, 0, 0}, {0, 1, 0});
    return model;
  }
  if (name == "box") return box();
  if (name == "sphere") return sphere();
  if (name == "ring") return ring();
  return std::nullopt;
}

}  // namespace adam
