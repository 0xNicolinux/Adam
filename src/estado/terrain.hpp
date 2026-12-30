#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "estado/model.hpp"
#include "estado/schema.hpp"

namespace adam {

// Um retângulo da imagem de alturas, em quadrados entre dois pontos dela.
struct TerrainCut {
  std::uint32_t column = 0, row = 0, columns = 0, rows = 0;
};

// Um túnel: tudo a menos de radius da linha entre dois pontos, contados do canto do terreno.
struct Bore {
  Vec3 from, to;
  float radius = 2;
};
constexpr float leastBore = 0.5F;
constexpr float mostBore = 60;

// Um arquivo .terrain.luau: um terreno feito de uma imagem de alturas.
struct Terrain {
  std::string heights;  // PNG; de 0, preto, a size.y, branco. Com 16 bits por ponto, não há degraus
  Vec3 size;            // da imagem inteira, em metros
  // Só esta parte da imagem, contada a partir do próprio canto. Dois cortes vizinhos emendam sem divisa.
  std::optional<TerrainCut> cut;
  Ground ground;
  std::vector<Bore> caves;  // já abertas no arquivo
};

}  // namespace adam
