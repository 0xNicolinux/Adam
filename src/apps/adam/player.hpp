#pragma once
#include "core/game.hpp"
#include "input/input.hpp"
#include "render2d/view.hpp"
#include "runtime/agent.hpp"
#include <fstream>
#include <vector>

namespace adam {
struct Options {
  std::string dir, record, replay, shot, trace, save, load, persist;
  bool restricted = false, play = false, head = false, agent = false,
       bot = false;
  int limit = -1;
};

// Uma partida 2D: regras, apresentação, fita de entradas e trace.
class Player : public AgentSession {
  Options options;
  Game game;
  View view;
  std::vector<std::pair<std::string, SDL_Scancode>> bindings;
  std::ofstream record, trace;
  std::ifstream tape;
  bool paused = false, quit = false;
  int frame = 0;
  double total = 0, worst = 0;
  bool measureFrames = false;
  double sim = 0, render = 0, audioMs = 0;
  std::vector<double> samples;
  void begin(const J &cmd) override;

  void reload();
  void events(Input &controls, bool &single, bool &capture);
  J held(Input &controls);

public:
  explicit Player(const Options &options);

  bool restores(const J &cmd) const override;
  void restore(const J &cmd) override;
  void tick(const J &input) override;
  void save(const std::string &path) override { game.save(path); }
  void shot(const std::string &path) override;
  J reply(const J &cmd) override;

  // Janela, replay ou execução automática até o limite. Imprime o relatório.
  void run();
};
} // namespace adam
