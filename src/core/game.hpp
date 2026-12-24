#pragma once
#include "script.hpp"
#include <map>
#include <optional>

namespace adam {
// Estado + regras em passos de 1/60 s. Não conhece janela, desenho nem som.
class Game {
  fs::path folder, progress;
  std::optional<Script> rules;
  J s, written;
  int retry = 0; // quadro em que tenta gravar de novo depois de uma falha de disco
  std::string name;
  std::map<std::string, J> slots; // vagas usadas nesta partida; no disco, com progresso ligado
  void useSlot(const J &wanted);
  void writeProgress();

public:
  explicit Game(fs::path folder);
  const J &state() const { return s; }
  const std::string &title() const { return name; }
  int frame() const { return s["frame"].get<int>(); }
  // Avança um quadro. Se as regras falharem, o estado continua o de antes.
  void step(const J &input);
  void save(const fs::path &path) const;
  void load(const fs::path &path);
  // Relê game.lua do disco e mantém o estado.
  void reload();
  // s.persist (recordes, progresso) sobrevive à partida neste arquivo. Só a janela e
  // --persist ligam isto: testes e replays dependem apenas de scene.json e das entradas.
  void keepProgress(const fs::path &path);
  fs::path progressPath() const;
  // Muda uma preferência do jogador (s.persist.settings), se o jogo guardar progresso.
  void prefer(const std::string &key, const J &value);
};
} // namespace adam
