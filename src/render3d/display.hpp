#pragma once
#include "audio/synth.hpp"
#include "vec.hpp"
#include <SDL3/SDL.h>
#include <string>

namespace adam::three {
// Janela OpenGL com as primitivas comuns aos jogos 3D. A tela lógica das
// sobreposições é 960 x 540.
struct Display {
  SDL_Window *window{};
  SDL_GLContext context{};
  audio::Speaker speaker;
  unsigned font = 0, texture = 0;
  int width, height;

  Display(bool hidden, int w, int h);
  ~Display();
  // Limpa a janela inteira e entra no modo 2D.
  void clear();
  // Perspectiva de primeira pessoa (73 graus).
  void camera(V eye, float yaw, float pitch);
  // Névoa linear entre start e end.
  void fog(V color, float start, float end);
  void line(V a, V b, unsigned c);
  void cube(V center, V size, unsigned color, bool textured = true);
  // Texto ancorado no mundo.
  void sign(V center, float unit, const std::string &msg, unsigned color);
  void overlay();
  void text(float x, float y, int scale, const std::string &msg,
            unsigned color);
  void rect(float x, float y, float w, float h, unsigned color);
  // Grava a janela atual em PNG.
  void save(const std::string &file);
  void sound(bool blast, int hz) { audio::burst(speaker, blast, hz); }
};
} // namespace adam::three
