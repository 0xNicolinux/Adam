#pragma once
#include <string>
#include <string_view>

#include "base/error.hpp"
#include "estado/block_map.hpp"
#include "estado/model.hpp"
#include "jogo/block_grid.hpp"

namespace adam {

// As imagens PNG de um mapa, já lidas do disco. relief pode vir vazia.
struct BlockImages {
  std::string image, relief;
};

// O mapa como um modelo comum. Só têm face os lados à vista, e cada pedaço de 16 por 16 casas é uma parte.
[[nodiscard]] Result<ModelFile> modelOf(const BlockMap& map, const BlockImages& images);

// O que segura os corpos: o chão e as paredes, ou, com ledges, só as lajes que se atravessam por baixo.
[[nodiscard]] Solid solidOf(const BlockMap& map, bool ledges);

// Um pedaço de um mapa que muda. A imagem dele é a de sheetOf, igual para todos os pedaços.
[[nodiscard]] Result<ModelFile> chunkOf(const BlockMap& map, BlockChunk chunk);
[[nodiscard]] Solid solidOf(const BlockMap& map, bool ledges, BlockChunk chunk);
// Só as imagens, com todos os quadrados que as letras do mapa podem mostrar.
[[nodiscard]] Result<ModelFile> sheetOf(const BlockMap& map, const BlockImages& images);

}  // namespace adam
