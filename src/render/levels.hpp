#pragma once
#include <cstdint>
#include <span>
#include <vector>

#include "estado/model.hpp"

namespace adam {

// Uma versão de uma malha: um pedaço da lista de índices. As mais leves usam os mesmos vértices.
struct Level {
  std::uint32_t first = 0, count = 0;
  float error = 0;  // até onde ela se afasta da inteira, em partes do raio da esfera da malha
};

struct Levels {
  std::vector<std::uint32_t> indices;  // de todas, uma depois da outra
  std::vector<Level> all;              // da inteira à mais leve
};

// A mais fina com até tantos triângulos; se nenhuma cabe, a mais leve.
[[nodiscard]] const Level& levelWithin(std::span<const Level> levels, std::uint32_t triangles);

// radius é o da esfera em volta da malha.
[[nodiscard]] Levels simplified(const ModelPart& part, float radius);

}  // namespace adam
