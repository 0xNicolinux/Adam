#pragma once
#include <chrono>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "app/picture.hpp"
#include "estado/world.hpp"
#include "interface/interface.hpp"
#include "jogo/game.hpp"
#include "plataforma/window.hpp"

namespace adam {

// O painel de quem faz o jogo, por cima dele: o que há no mundo e quanto cada parte custa. F1 abre, F2 pausa,
// F3 anda um passo e F5, mesmo com ele fechado, recomeça a partida.
class Inspector {
 public:
  // Já aberto neste objeto: "state", "#12" ou o called de uma peça.
  void open(const std::string& object) { open_ = true, wanted_ = object; }

  // As teclas, o ponteiro e o que se digita no painel, a cada quadro, antes de o jogo os ler.
  void handle(Picture& picture, Window& window);
  // Põe o painel em dia.
  void show(const Game& game, Picture& picture);

  [[nodiscard]] bool isOpen() const { return open_; }
  [[nodiscard]] bool paused() const { return paused_; }
  // F3 foi apertado: um passo, mesmo em pausa.
  [[nodiscard]] bool takeStep() { return std::exchange(oneStep_, false); }
  [[nodiscard]] bool takeRestart() { return std::exchange(restart_, false); }

 private:
  void fillObjects(const World& world);
  void fillFields(const World& world);

  bool open_ = false, paused_ = false, oneStep_ = false, restart_ = false, stale_ = true;
  std::string wanted_ = "state", filter_;
  std::optional<EntityId> chosen_;
  std::vector<EntityId> rows_;  // o objeto de cada linha
  Inspected view_;
  std::chrono::steady_clock::time_point shown_;
};

}  // namespace adam
