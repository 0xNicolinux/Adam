#pragma once
#include "core/game.hpp"
#include "media/audio.hpp"
#include "media/canvas.hpp"
#include "media/input.hpp"
#include <fstream>
#include <iosfwd>

namespace adam {
struct Options {
  std::string folder, replay, record, trace, digest, load, save, shot, wav, persist, times;
  bool agent = false, headless = false, released = false, live = false; // released: jogo empacotado
  int frames = -1, scale = 1;
};

// Uma partida: regras, tela, som e as fitas de entrada. Sem janela, desenha na CPU e só
// quando alguém pede uma captura.
class Player {
public:
  explicit Player(Options options);
  ~Player();
  Player(const Player &) = delete;
  Player &operator=(const Player &) = delete;
  // Joga pela janela, pela fita ou por frames, conforme as opções.
  void run();
  // Protocolo JSONL: um comando por linha, uma resposta por linha. Devolve quantos falharam.
  int serve(std::istream &in, std::ostream &out);

private:
  Options options;
  Game game;
  Screen screen;
  SDL_Window *window = nullptr;
  SDL_Surface *surface = nullptr;
  SDL_Renderer *renderer = nullptr;
  SDL_GPUDevice *gpu = nullptr; // só com o palco
  SDL_Texture *page = nullptr;  // onde o palco desenha sem janela
  std::unique_ptr<Canvas> canvas;
  std::unique_ptr<Audio> audio;
  std::ofstream record, trace, digest, times;
  // Ritmo e detalhe escolhidos pelo jogador, já em vigor.
  struct Rhythm {
    bool vsync = true;
    int fps = 0; // 0: sem limite
    Uint64 screen = 0;
    bool operator==(const Rhythm &) const = default;
  } rhythm;
  std::vector<float> recent; // duração dos últimos quadros, em ms
  float shownRate = 0, shownTime = 0;
  std::string error; // mostrado na janela até recarregar

  void openWindow();
  void openSurface();
  SDL_Renderer *stageRenderer(SDL_Window *where);
  Canvas &picture(); // cria a tela na primeira captura
  void step(const J &input);
  void observe(const J &input); // trace e digest
  void shot(const std::string &path);
  void reload();
  J command(const J &cmd);
  J profile(int steps, const J &input);
  std::vector<std::pair<int, J>> tape(const std::string &path) const; // passos e entrada de cada linha
  void windowLoop();
  void judge(float ms, const J &settings, float target); // mede o ritmo e, no automático, baixa o detalhe
  void meter();
  void stopped(const std::string &what); // guarda o erro e escolhe o que mostrar
  fs::path levelFile() const;
  void hotkey(SDL_Keycode key, bool &quit);
};
} // namespace adam
