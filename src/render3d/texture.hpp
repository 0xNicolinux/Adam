#pragma once
#include "assets/model.hpp"
#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>
#include <map>

namespace adam::three {
// Envia pixels RGBA8 para uma textura nova.
unsigned uploadTexture(int w, int h, const void *pixels, int filter);
// Converte e envia a superfície, que é destruída. Devolve 0 em caso de falha.
unsigned surfaceTexture(SDL_Surface *surface, int filter);

// Texturas PNG ou JPG embutidas em modelos, enviadas no primeiro uso.
// clear() é explícito: o contexto OpenGL pode sumir antes do dono.
class TextureCache {
  std::map<const models::Part *, unsigned> textures;

public:
  // 0 quando a parte não tem textura ou a imagem é inválida.
  unsigned get(const models::Part &part);
  void clear();
};

// Desenha os triângulos de uma parte. color(vértice) devolve a cor já
// iluminada, pois o editor e o draw.lua iluminam de formas diferentes.
template <class Color>
void drawPart(const models::Part &part, unsigned texture, Color color) {
  if (texture) {
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, texture);
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, .4);
  }
  glBegin(GL_TRIANGLES);
  for (auto &v : part.vertices) {
    glm::vec3 c = color(v);
    glColor3fv(&c.x);
    glNormal3fv(&v.normal.x);
    glTexCoord2fv(&v.uv.x);
    glVertex3fv(&v.position.x);
  }
  glEnd();
  glDisable(GL_TEXTURE_2D);
  glDisable(GL_ALPHA_TEST);
}
} // namespace adam::three
