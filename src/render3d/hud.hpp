#pragma once
#include "display.hpp"
#include "light.hpp"
#include "render2d/toolkit.hpp"

namespace adam::three {
// Envia texto, imagens e formas do Toolkit para o OpenGL.
struct Hud : draw::Backend {
  Display *display = nullptr;
  Lighting *lighting = nullptr;
  float pixels = 1; // pixels por unidade lógica

  std::uintptr_t upload(SDL_Surface *rgba, bool linear) override;
  void release(std::uintptr_t texture) override;
  void mesh(const draw::Mesh &mesh) override;
  void quad(const draw::Image &image, const draw::Quad &quad) override;
  void pixelText(float x, float y, const char *text, unsigned color,
                 int scale) override;
  float scale() override { return pixels; }
};
} // namespace adam::three
