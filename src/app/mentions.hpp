#pragma once
#include <string>
#include <string_view>
#include <vector>

#include "base/asset.hpp"
#include "jogo/scenes.hpp"

namespace adam {

// Os arquivos que as regras citam pelo nome, na ordem em que aparecem. É um palpite tirado do texto, para
// adiantar a leitura: um nome que não existe não é erro. Um montado durante a partida só entra se as regras
// citarem todos de uma vez, com um *: "objetos/*.glb".
struct Mentions {
  SceneNeeds needs;
  std::vector<std::string> sounds;
  std::vector<std::string> screens;  // as imagens das telas: panel = "ui/*.png"
};

// Olha rules e os arquivos que ele pede com require.
// As mesmas citações, sem o resto do texto: mentionsOf acha nelas o que acharia nele.
[[nodiscard]] std::string citationsOf(std::string_view rules);
[[nodiscard]] Mentions mentionsOf(std::string_view rules, const ReadAsset& read, const ListAssets& list = {});

}  // namespace adam
