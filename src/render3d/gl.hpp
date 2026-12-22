#pragma once
#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>
#include <stdexcept>
#include <string>

// Funções de OpenGL acima da 1.1 são resolvidas no contexto atual.
namespace adam::three {
template <class F> F glProc(const char *name) {
  auto f = reinterpret_cast<F>(SDL_GL_GetProcAddress(name));
  if (!f)
    throw std::runtime_error(std::string("OpenGL sem ") + name);
  return f;
}
} // namespace adam::three
#define ADAM_GL(type, name) static auto name##_ = ::adam::three::glProc<type>(#name)
