#include "hud.hpp"
#include "texture.hpp"
#include <cmath>
#include <utility>

namespace adam::three {
namespace {
// Mistura por alfa sem alterar o estado que o resto do desenho espera.
struct Blend {
  Blend() {
    glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_CURRENT_BIT);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_ALPHA_TEST);
  }
  ~Blend() { glPopAttrib(); }
};
} // namespace

std::uintptr_t Hud::upload(SDL_Surface *rgba, bool linear) {
  return uploadTexture(rgba->w, rgba->h, rgba->pixels,
                       linear ? GL_LINEAR : GL_NEAREST);
}
void Hud::release(std::uintptr_t t) {
  GLuint name = GLuint(t);
  glDeleteTextures(1, &name);
}
void Hud::mesh(const draw::Mesh &m) {
  if (lighting->shadowPass)
    return;
  Unlit unlit(*lighting);
  Blend blend;
  glDisable(GL_TEXTURE_2D);
  glBegin(GL_TRIANGLES);
  for (int i : m.index) {
    auto &v = m.vertices[i];
    glColor4f(v.color.r, v.color.g, v.color.b, v.color.a * lighting->opacity);
    glVertex2f(v.position.x, v.position.y);
  }
  glEnd();
}
void Hud::quad(const draw::Image &image, const draw::Quad &q) {
  if (lighting->shadowPass)
    return;
  Unlit unlit(*lighting);
  Blend blend;
  glEnable(GL_TEXTURE_2D);
  glBindTexture(GL_TEXTURE_2D, GLuint(image.handle));
  glColor4f(q.tint.r, q.tint.g, q.tint.b, q.tint.a * lighting->opacity);
  float u0 = q.source.x / image.w, u1 = (q.source.x + q.source.w) / image.w,
        v0 = q.source.y / image.h, v1 = (q.source.y + q.source.h) / image.h;
  if (q.flip)
    std::swap(u0, u1);
  float cx = q.area.x + q.area.w / 2, cy = q.area.y + q.area.h / 2,
        a = float(q.angle) * 3.14159265f / 180, c = std::cos(a),
        s = std::sin(a);
  const float corner[4][4] = {
      {-1, -1, u0, v0}, {1, -1, u1, v0}, {1, 1, u1, v1}, {-1, 1, u0, v1}};
  glBegin(GL_QUADS);
  for (auto &k : corner) {
    float x = k[0] * q.area.w / 2, y = k[1] * q.area.h / 2;
    glTexCoord2f(k[2], k[3]);
    glVertex2f(cx + x * c - y * s, cy + x * s + y * c);
  }
  glEnd();
}
void Hud::pixelText(float x, float y, const char *text, unsigned color,
                    int scale) {
  if (lighting->shadowPass)
    return;
  display->text(x, y, scale, text, color);
}
} // namespace adam::three
