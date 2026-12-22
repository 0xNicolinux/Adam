#pragma once
#include "json.hpp"
#include <memory>
#include <string>
struct lua_State;

namespace adam {
// Cena + regras em passos de 1/60 s. Não conhece janela, desenho nem som.
class Game {
  std::unique_ptr<lua_State, void (*)(lua_State *)> vm;
  J s;
  std::string project, progress;
  J written;
  void validate() const;
  void writeProgress();

public:
  Game(const std::string &dir, bool restricted);
  const J &state() const { return s; }
  void moveEntity(unsigned index, int dx, int dy);
  void save(const std::string &path) const;
  void load(const std::string &path);
  void restore(J state);
  // s.persist sobrevive à partida neste arquivo. Só a janela e --persist
  // ligam isto: testes e replays dependem apenas de scene.json e das entradas.
  std::string persistPath() const;
  void keepProgress(const std::string &path);
  // Troca regras e estado por next, mantendo o arquivo de progresso.
  void adopt(Game next) {
    vm = std::move(next.vm);
    s = std::move(next.s);
    project = std::move(next.project);
  }
  void tick(const J &input);
};
} // namespace adam
