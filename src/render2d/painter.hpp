#pragma once
#include "text/fonts.hpp"
#include <SDL3/SDL.h>
#include <string>

// Operações mínimas sobre SDL_Renderer, com cores 0xRRGGBB.
namespace adam {
void paint(SDL_Renderer *r, unsigned color);
void fillRect(SDL_Renderer *r, float x, float y, float w, float h,
              unsigned color);
// Texto com a fonte de depuração da SDL.
void drawText(SDL_Renderer *r, float x, float y, const char *text,
              unsigned color, float scale);
// Texto TTF das telas da própria engine (sem draw.lua, inspetor, pausa).
void drawLabel(SDL_Renderer *r, text::Fonts &fonts, float x, float y,
               const std::string &str, unsigned color, float size = 17,
               const char *font = "sans");
} // namespace adam
