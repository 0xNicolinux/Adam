#pragma once
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include "estado/schema.hpp"

namespace adam {

// Igual a Vertex em shaders/scene.slang.
struct Vertex {
  Vec3 at;
  float u = 0;
  Vec3 normal;
  float v = 0;
};

struct Model {
  std::vector<Vertex> vertices;
  std::vector<std::uint32_t> indices;
};

// As formas que já vêm na engine, de um metro de fora a fora. Vazio se o nome não for de nenhuma.
[[nodiscard]] std::optional<Model> builtInModel(std::string_view name);

}  // namespace adam
