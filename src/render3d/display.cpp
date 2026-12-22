#include "display.hpp"
#include "texture.hpp"
#include <algorithm>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <random>
#include <stdexcept>
#include <vector>

namespace adam::three {
static void ensure(bool ok) {
  if (!ok)
    throw std::runtime_error(SDL_GetError());
}
static void tint(unsigned c, float light = 1) {
  glColor3ub(((c >> 16) & 255) * light, ((c >> 8) & 255) * light,
             (c & 255) * light);
}
Display::Display(bool hidden, int w, int h) : width(w), height(h) {
  ensure(SDL_Init(SDL_INIT_VIDEO));
  SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
  // MSAA 4x; sem suporte do driver, abre sem antisserrilhado.
  for (int samples : {4, 0}) {
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, samples > 0);
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, samples);
    window =
        SDL_CreateWindow("Adam", w, h,
                         SDL_WINDOW_OPENGL | (hidden ? SDL_WINDOW_HIDDEN : 0));
    context = window ? SDL_GL_CreateContext(window) : nullptr;
    if (context)
      break;
    SDL_DestroyWindow(window);
    window = nullptr;
  }
  ensure(context);
  SDL_GL_SetSwapInterval(0);
  if (!hidden) {
    SDL_SetWindowRelativeMouseMode(window, true);
    speaker.open();
  }
  // Atlas da fonte de blocos: ASCII e Latin-1 (acentos).
  auto *s = SDL_CreateSurface(256 * 8, 8, SDL_PIXELFORMAT_RGBA32);
  ensure(s);
  auto *r = SDL_CreateSoftwareRenderer(s);
  ensure(r);
  SDL_SetRenderDrawColor(r, 255, 255, 255, 255);
  for (int n = 32; n < 256; n++) {
    if (n >= 127 && n < 161)
      continue;
    char str[3] = {char(n)};
    if (n > 127)
      str[0] = char(0xc0 | (n >> 6)), str[1] = char(0x80 | (n & 63));
    SDL_RenderDebugText(r, n * 8, 0, str);
  }
  SDL_RenderPresent(r);
  font = uploadTexture(256 * 8, 8, s->pixels, GL_NEAREST);
  SDL_DestroyRenderer(r);
  SDL_DestroySurface(s);
  std::mt19937 rng(72);
  unsigned pixels[64 * 64];
  for (int y = 0; y < 64; y++)
    for (int x = 0; x < 64; x++) {
      int v = 209 + rng() % 47;
      if (y % 16 == 0 || (x + (y / 16 % 2) * 16) % 32 == 0)
        v -= 38;
      if (rng() % 40 == 0)
        v -= 55;
      pixels[y * 64 + x] = 0xff000000u | v * 0x10101;
    }
  texture = uploadTexture(64, 64, pixels, GL_NEAREST);
}
Display::~Display() {
  speaker.close();
  glDeleteTextures(1, &font);
  glDeleteTextures(1, &texture);
  SDL_GL_DestroyContext(context);
  SDL_DestroyWindow(window);
  SDL_Quit();
}
void Display::overlay() {
  glDisable(GL_FOG);
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_TEXTURE_2D);
  glMatrixMode(GL_PROJECTION);
  glLoadIdentity();
  glOrtho(0, 960, 540, 0, -1, 1);
  glMatrixMode(GL_MODELVIEW);
  glLoadIdentity();
}
void Display::rect(float x, float y, float w, float h, unsigned c) {
  tint(c);
  glRectf(x, y, x + w, y + h);
}
void Display::clear() {
  glViewport(0, 0, width, height);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  overlay();
}
void Display::camera(V eye, float yaw, float pitch) {
  glEnable(GL_DEPTH_TEST);
  auto p = glm::perspective(glm::radians(73.f), 16.f / 9, .045f, 150.f);
  glMatrixMode(GL_PROJECTION);
  glLoadMatrixf(glm::value_ptr(p));
  glMatrixMode(GL_MODELVIEW);
  glLoadIdentity();
  glRotatef(-glm::degrees(pitch), 1, 0, 0);
  glRotatef(glm::degrees(yaw), 0, 1, 0);
  glScalef(1, 1, -1);
  glTranslatef(-eye.x, -eye.y, -eye.z);
}
void Display::fog(V c, float start, float end) {
  float color[] = {c.r, c.g, c.b, 1};
  glFogfv(GL_FOG_COLOR, color);
  glFogi(GL_FOG_MODE, GL_LINEAR);
  glFogf(GL_FOG_START, start);
  glFogf(GL_FOG_END, end);
  glEnable(GL_FOG);
}
void Display::cube(V p, V d, unsigned c, bool tex) {
  if (tex) {
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, texture);
  }
  glBegin(GL_QUADS);
  for (int k = 0; k < 3; k++) {
    int a = (k + 1) % 3, b = (k + 2) % 3;
    for (int side : {-1, 1}) {
      tint(c, k == 0 ? .72f : k == 1 ? (side > 0 ? 1.f : .46f) : .9f);
      V v = p - d * .5f;
      v[k] = p[k] + side * d[k] * .5f;
      glTexCoord2f(0, 0);
      glVertex3fv(glm::value_ptr(v));
      v[a] += d[a];
      glTexCoord2f(d[a] / 4, 0);
      glVertex3fv(glm::value_ptr(v));
      v[b] += d[b];
      glTexCoord2f(d[a] / 4, d[b] / 4);
      glVertex3fv(glm::value_ptr(v));
      v[a] -= d[a];
      glTexCoord2f(0, d[b] / 4);
      glVertex3fv(glm::value_ptr(v));
    }
  }
  glEnd();
  glDisable(GL_TEXTURE_2D);
}
static void letters(unsigned font, float x, float y, float z, float w, float h,
                    const std::string &str, unsigned c) {
  glEnable(GL_TEXTURE_2D);
  glBindTexture(GL_TEXTURE_2D, font);
  glEnable(GL_ALPHA_TEST);
  glAlphaFunc(GL_GREATER, .5);
  tint(c);
  glBegin(GL_QUADS);
  const char *at = str.c_str();
  while (Uint32 ch = SDL_StepUTF8(&at, nullptr)) {
    if (ch > 255)
      ch = '?';
    float u = ch / 256.f, v = (ch + 1) / 256.f;
    glTexCoord2f(u, 0);
    glVertex3f(x, y, z);
    glTexCoord2f(v, 0);
    glVertex3f(x + w, y, z);
    glTexCoord2f(v, 1);
    glVertex3f(x + w, y + h, z);
    glTexCoord2f(u, 1);
    glVertex3f(x, y + h, z);
    x += w;
  }
  glEnd();
  glDisable(GL_ALPHA_TEST);
  glDisable(GL_TEXTURE_2D);
}
void Display::text(float x, float y, int scale, const std::string &m,
                   unsigned c) {
  letters(font, x, y, 0, scale * 8, scale * 8, m, c);
}
void Display::sign(V p, float unit, const std::string &m, unsigned c) {
  letters(font, p.x - unit * SDL_utf8strlen(m.c_str()) / 2, p.y + unit / 2, p.z, unit, -unit, m,
          c);
}
void Display::save(const std::string &path) {
  std::vector<unsigned> pixels(width * height);
  glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
  for (int y = 0; y < height / 2; y++)
    std::swap_ranges(pixels.begin() + y * width,
                     pixels.begin() + (y + 1) * width,
                     pixels.begin() + (height - 1 - y) * width);
  auto *s = SDL_CreateSurfaceFrom(width, height, SDL_PIXELFORMAT_RGBA32,
                                  pixels.data(), width * 4);
  ensure(s);
  bool ok = SDL_SavePNG(s, path.c_str());
  SDL_DestroySurface(s);
  ensure(ok);
}
void Display::line(V a, V b, unsigned c) {
  tint(c);
  glBegin(GL_LINES);
  glVertex3fv(glm::value_ptr(a));
  glVertex3fv(glm::value_ptr(b));
  glEnd();
}
} // namespace adam::three
