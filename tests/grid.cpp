// Contrato por turnos pela API C++ de Game, sem executável.
#include "core/game.hpp"
#include <stdexcept>
int main() {
  adam::Game game("tests/fixtures/grid", true);
  auto move = [&](const char *key) {
    adam::J action;
    action[key] = true;
    game.tick(action);
    game.tick(action);
    game.tick(adam::J(Json::objectValue));
  };
  for (int n = 0; n < 3; ++n)
    move("right");
  if (game.state()["turn"].asInt() != 2)
    throw std::runtime_error("wall or key repeat");
  move("up");
  for (int n = 0; n < 4; ++n)
    move("right");
  move("down");
  move("left");
  auto &s = game.state();
  if (s["turn"].asInt() != 8 || s["status"].asString() != "WON" ||
      s["frame"].asInt() != 30)
    throw std::runtime_error("turn contract");
}
