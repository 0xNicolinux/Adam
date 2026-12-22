#include "painter.hpp"

namespace adam {
void paint(SDL_Renderer *r, unsigned c) {
  SDL_SetRenderDrawColor(r, c >> 16, c >> 8, c, 255);
}
void fillRect(SDL_Renderer *r, float x, float y, float w, float h, unsigned c) {
  paint(r, c);
  SDL_FRect area{x, y, w, h};
  SDL_RenderFillRect(r, &area);
}
void drawText(SDL_Renderer *r, float x, float y, const char *text, unsigned c,
              float scale) {
  paint(r, c);
  SDL_SetRenderScale(r, scale, scale);
  SDL_RenderDebugText(r, x / scale, y / scale, text);
  SDL_SetRenderScale(r, 1, 1);
}
void drawLabel(SDL_Renderer *r, text::Fonts &fonts, float x, float y,
               const std::string &str, unsigned c, float size,
               const char *font) {
  auto surface = fonts.render({font, size}, str);
  if (!surface)
    return;
  auto *t = SDL_CreateTextureFromSurface(r, surface.get());
  if (!t)
    return;
  SDL_SetTextureColorMod(t, c >> 16, c >> 8, c);
  SDL_FRect area{x, y, float(surface->w), float(surface->h)};
  SDL_RenderTexture(r, t, nullptr, &area);
  SDL_DestroyTexture(t);
}
} // namespace adam
