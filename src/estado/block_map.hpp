#pragma once
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "estado/schema.hpp"

namespace adam {

// O que um símbolo do mapa é para a física e para os vizinhos.
enum class BlockShape : std::uint8_t {
  block,
  none,   // só aparência
  ledge,  // segura só quem vem de cima
  // Rampas, pelo lado para onde sobem: direita e esquerda do texto, e longe e perto de quem olha.
  rampRight,
  rampLeft,
  rampFar,
  rampNear
};

// Um quadrado da imagem, contando de 0 a partir do canto de cima à esquerda.
struct BlockTile {
  std::uint32_t column = 0, row = 0;
  auto operator<=>(const BlockTile&) const = default;
};

struct Block {
  BlockShape shape = BlockShape::block;
  BlockTile tile, top, side;  // a face da frente, a de cima e as outras
  // Os 16 quadrados a partir de cada tile, em 4 por 4, são as formas de se juntar aos vizinhos iguais.
  // Soma-se 1 se há um acima, 2 à direita, 4 abaixo e 8 à esquerda; o resto por 4 é a coluna, e o quociente,
  // a linha.
  bool joins = false;
};

// Um arquivo .map.luau: um mapa escrito com letras.
struct BlockMap {
  std::string image, relief;
  std::uint32_t cell = 16;  // lado de cada quadrado da imagem, em pontos
  float size = 1;           // lado de cada bloco, em metros
  float depth = 1;          // espessura de cada camada; 0 = figuras planas
  bool floor = false;       // visto de cima: as linhas vão para longe, e as camadas se empilham para o alto
  std::map<char, Block> blocks;
  std::string marks;  // letras que só marcam um lugar, para as regras
  std::vector<std::vector<std::string>> layers;
  // As casas que as regras puseram fora do arquivo: a coluna, a altura e a distância de cada uma.
  std::map<std::array<int, 3>, char> grown;
};

// O meio de cada lugar marcado com esta letra, a partir do canto do mapa.
[[nodiscard]] std::vector<Vec3> placesOf(const BlockMap& map, char mark);
// O meio de uma casa. row conta de cima para baixo, como no arquivo.
[[nodiscard]] Vec3 cellCenter(const BlockMap& map, std::size_t layer, std::size_t row, std::size_t column);

}  // namespace adam
