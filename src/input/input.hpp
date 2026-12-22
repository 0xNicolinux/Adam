#pragma once
#include "core/json.hpp"
#include <SDL3/SDL.h>
#include <set>
#include <string>

namespace adam {
// Teclado, mouse e controle com os mesmos nomes no runtime 2D e no 3D.
// Um toque mais curto que um passo fica retido até o próximo consume().
class Input {
  std::set<std::string> latched;
  SDL_Gamepad *pad = nullptr;

public:
  Input();
  ~Input();
  Input(const Input &) = delete;
  Input &operator=(const Input &) = delete;

  void event(const SDL_Event &ev);
  // pointerX e pointerY chegam já em coordenadas de jogo (960 x 540).
  J sample(float pointerX, float pointerY);
  // Aplica os toques retidos a um passo e os descarta.
  J consume(J input);
};
} // namespace adam
