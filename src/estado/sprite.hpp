#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "estado/block_map.hpp"

namespace adam {

// Um movimento desenhado quadro a quadro.
struct SpriteClip {
  std::string name;
  std::vector<BlockTile> frames;  // na ordem em que aparecem
  float rate = 10;                // quadros por segundo
};

// Um arquivo .sprite.luau: os movimentos de um personagem em uma imagem só.
struct Sprite {
  std::string image, relief;
  std::uint32_t cellWidth = 32, cellHeight = 32;  // de cada quadro, em pontos
  float tall = 1;                                 // a altura de um quadro na cena, em metros
  float foot = 0;                                 // quantos pontos há embaixo dos pés
  float middle = 0;  // quantos pontos o meio do corpo está à direita do meio do quadro
  std::vector<SpriteClip> clips;
};

}  // namespace adam
