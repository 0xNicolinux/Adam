#pragma once
#include "core/json.hpp"
#include "text/fonts.hpp"
#include <SDL3/SDL.h>

namespace adam {
// Desenho padrão de cenas sem draw.lua. highlight < 0 não destaca entidade.
void drawScene(SDL_Renderer *r, text::Fonts &fonts, const J &state,
               int highlight);
// Painel lateral de revisão, usado sem --play.
void drawInspector(SDL_Renderer *r, text::Fonts &fonts, const J &state,
                   int selected, bool paused);
} // namespace adam
