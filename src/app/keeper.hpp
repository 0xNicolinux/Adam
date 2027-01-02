#pragma once
#include <future>
#include <string>
#include <vector>

#include "app/picture.hpp"
#include "base/error.hpp"
#include "estado/world.hpp"
#include "jogo/game.hpp"
#include "jogo/player.hpp"

namespace adam {

// Guarda no disco o que fica de uma partida para outra: recordes, opções e botões trocados.
class Keeper {
 public:
  // folder vazia: nada é lido nem guardado.
  static Result<Keeper> open(const std::string& folder);

  [[nodiscard]] const PlayerData& data() const { return data_; }
  // Só grava se algo mudou. Volta com o arquivo pronto.
  Result<void> save(const World& world);
  // O mesmo sem esperar o disco, que leva vários quadros: um erro aparece na chamada seguinte.
  Result<void> saveSoon(const World& world);

  // Deixa em queda.txt, ao lado do progresso, o que a placa disse antes de parar.
  [[nodiscard]] Result<void> note(const std::string& text) const;

  // As fotos com stillKept: leva ao disco as que chegaram e mostra as que já estão lá, sem esperar por ele.
  Result<void> keepStills(Picture& picture);

  // Põe no jogo os botões que a pessoa trocou.
  void applyButtons(Game& game) const;
  // Troca o botão de uma ação e lembra dele.
  void rebind(Game& game, const std::string& action, const std::string& button);
  void forgetButtons() { data_.buttons.clear(); }

 private:
  std::string file_;
  PlayerData data_;
  std::string written_;
  std::future<Result<void>> writing_;
  struct Photo {
    std::string name;
    std::future<Result<void>> writing;
  };
  std::string folder_;
  bool reads_ = false;         // as telas já sabem onde elas ficam
  std::vector<Photo> photos_;  // indo para o disco

  Result<void> finish();
};

}  // namespace adam
