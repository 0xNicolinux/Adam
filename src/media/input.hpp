#pragma once
#include "core/json.hpp"
#include <SDL3/SDL.h>
#include <array>
#include <set>

namespace adam {
// Teclado, mouse e até dois controles viram nomes de ação. Um toque mais curto que um
// quadro fica retido até o próximo take().
class Input {
  std::set<std::string> latched;
  std::vector<std::pair<std::string, SDL_Scancode>> extra, keymap;
  std::vector<std::pair<std::string, int>> padmap; // botão, ou 100 + eixo para gatilhos
  std::array<std::array<bool, 2>, 2> pulled{};     // gatilhos já apertados
  J chosen;                                        // teclas trocadas pelo jogador
  std::string pressed, device; // última tecla ou botão · controle em uso, vazio no teclado
  std::array<SDL_Gamepad *, 2> pads{};
  float wheel = 0;
  bool away = false; // a janela está sem foco
  size_t lastPad = 0;

public:
  // bindings de scene.json: {"mapa": "Tab"}, com nomes de tecla da SDL.
  explicit Input(const J &scene);
  ~Input();
  Input(const Input &) = delete;
  Input &operator=(const Input &) = delete;
  void event(const SDL_Event &event);
  // s.persist.settings.keys = {acao = {"Space", "pad:a"}} troca as teclas daquela ação.
  void use(const J &wanted);
  void rumble(const J &wanted); // {low, high, seconds}
  // O que vale neste quadro; pointer já em coordenadas do jogo.
  J take(SDL_FPoint pointer);
};
} // namespace adam
