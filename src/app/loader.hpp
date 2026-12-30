#pragma once
#include <mutex>
#include <set>
#include <string>

#include "app/folder.hpp"
#include "app/picture.hpp"
#include "base/workers.hpp"
#include "jogo/game.hpp"
#include "jogo/scenes.hpp"
#include "som/sound.hpp"

namespace adam {

// Carrega em outras threads o que as cenas por perto vão pedir, e o que as regras citam pelo nome. É só
// adiantamento: a partida e a imagem saem iguais sem ele, porque quem precisa de algo que não está pronto
// espera.
class Loader {
 public:
  // A partida, o desenho e o som precisam durar mais que ele. Os dois últimos podem ser vazios.
  // A pasta também: ela lê os arquivos do jogo, em qualquer thread.
  Loader(Game& game, Picture* picture, Sound* sound, Folder& folder);

  // Olha a partida depois de cada passo.
  void follow();
  // Para tudo, antes de a partida ou os arquivos mudarem. O próximo follow recomeça.
  void rest();

 private:
  void askScene(const std::string& name);
  void loadRules();
  void loadScene(const std::string& name);
  // soon: passa na frente do que as regras só citam.
  void load(const SceneNeeds& needs, bool soon = true);

  Game& game_;
  Picture* picture_;
  Sound* sound_;
  Folder& folder_;
  std::set<std::string> near_;   // as cenas por perto no último passo
  std::mutex mutex_;             // guarda asked_
  std::set<std::string> asked_;  // as cenas já pedidas
  Workers workers_;              // por último: para antes de o resto sumir
};

}  // namespace adam
