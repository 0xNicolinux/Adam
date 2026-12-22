#pragma once
#include "vec.hpp"
#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>
#include <glm/glm.hpp>

namespace adam::three {
// Direção padrão do sol, usada também no sombreamento sem gfx.light.
V defaultSun();

// Configuração de gfx.light; vale até o fim do quadro.
struct Light {
  bool custom = false, shadows = false, hasCenter = false;
  V direction = defaultSun();
  V color{1};
  V ambient{1};
  float intensity = .7f, ambientLevel = .45f;
  float strength = 1, area = 24;
  V center{0};
  int size = 2048;
  // O mapa de sombra feito com "other" serve para esta luz?
  bool sameShadow(const Light &other) const;
};

// Luz por pixel e shadow map (GLSL 1.20 sobre a geometria imediata).
class Lighting {
  unsigned program = 0, fbo = 0, depth = 0;
  int depthSize = 0;
  bool mapped = false, foggy = false;
  glm::mat4 lightClip{1};
  void build();
  int at(const char *name);

public:
  Light light;
  glm::mat4 view{1}; // câmera principal mais recente
  bool shadowPass = false;
  bool active = false; // programa ligado: enviar cor lisa e normal
  float opacity = 1;   // gfx.alpha
  // Chamado por gfx.camera depois de carregar a modelview.
  void camera(const glm::mat4 &modelview, V target);
  void activate();
  void deactivate();
  void apply(); // reenvia os uniforms
  void textured(bool on);
  void fog(bool on);
  void receive(bool on); // liga ou desliga a sombra recebida
  void beginShadow(const Light &from);
  void endShadow();
  void release();
};

// Desliga o programa de luz enquanto desenha algo sem sombreamento.
struct Unlit {
  Lighting &l;
  bool was;
  explicit Unlit(Lighting &lighting) : l(lighting), was(lighting.active) {
    l.deactivate();
  }
  ~Unlit() {
    if (was)
      l.activate();
  }
};
} // namespace adam::three
