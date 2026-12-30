#pragma once
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "estado/block_map.hpp"
#include "jogo/block_grid.hpp"

namespace adam {

// Um pedaço de mapa ou terreno que muda é um modelo cujo nome diz tudo o que mudou nele:
// "cave.map.luau@2,0:..." é o pedaço na coluna 2, linha 0. Assim ele cabe em look.model e em body.solid, vai
// na foto e é refeito em qualquer lugar. Sem coluna nem linha, "cave.map.luau@" são só as imagens do mapa.
struct ChunkName {
  std::string file;
  int x = 0, along = 0;
  std::string edits;
  bool isSheet = false;

  [[nodiscard]] std::string text() const;
};
// Vazio se o nome não for de um pedaço.
[[nodiscard]] std::optional<ChunkName> readChunkName(std::string_view name);
[[nodiscard]] inline bool isChunk(std::string_view name) { return name.contains(".luau@"); }

// Uma casa trocada. O pedaço também guarda as da borda dos vizinhos: elas mudam as faces dele.
struct BlockEdit {
  Cell cell;
  char letter = '.';
};
[[nodiscard]] std::string writeEdits(const std::vector<BlockEdit>& edits, BlockChunk chunk, bool floor);
[[nodiscard]] std::optional<std::vector<BlockEdit>> readEdits(std::string_view text, BlockChunk chunk,
                                                              bool floor);
// A letra desta casa no mapa, que precisa estar completo; nullptr fora dele.
[[nodiscard]] char* letterAt(BlockMap& map, Cell cell);
// Completa as linhas com vazio, para toda casa ter a sua letra.
void complete(BlockMap& map);

}  // namespace adam
