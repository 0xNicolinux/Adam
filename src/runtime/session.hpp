#pragma once
#include "core/game.hpp"
#include <SDL3/SDL_keycode.h>

namespace adam {
// Recarrega as regras do disco mantendo o estado atual.
inline Game reloaded(const std::string &dir, bool restricted, const J &state) {
  Game next(dir, restricted);
  next.restore(state);
  return next;
}

// Atalhos da partida comuns ao 2D e ao 3D: F5 recarrega, F6 salva, F9 carrega.
template <class Reload>
void sessionKey(SDL_Keycode key, Game &game, Reload reload) {
  constexpr const char *quickSave = "adam-save.json";
  if (key == SDLK_F5)
    reload();
  if (key == SDLK_F6)
    game.save(quickSave);
  if (key == SDLK_F9)
    game.load(quickSave);
}
} // namespace adam
