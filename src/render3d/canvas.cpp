#include "canvas.hpp"
#include "commands.hpp"
#include "gl.hpp"
#include <algorithm>

namespace adam::three {
namespace {
const luaL_Reg functions[] = {
    {"line", gfx::line},         {"camera", gfx::camera},
    {"box", gfx::box},           {"ball", gfx::ball},
    {"cylinder", gfx::cylinder}, {"model", gfx::model},
    {"shader", gfx::shader},     {"alpha", gfx::alpha},
    {"fog", gfx::fog},           {"disc", gfx::disc},
    {"rect", gfx::rect},         {"overlay", gfx::overlay},
    {"plane", gfx::plane},       {"billboard", gfx::billboard},
    {"light", gfx::light},       {"push", gfx::push},
    {"pop", gfx::pop},           {"translate", gfx::translate},
    {"rotate", gfx::rotate},     {"mesh", gfx::mesh},
    {"blend", gfx::blend},       {"bloom", gfx::bloom},
    {nullptr, nullptr}};
void limit(lua_State *l, lua_Debug *) {
  luaL_error(l, "draw instruction limit");
}
constexpr int drawLimit = 2000000;
// gradient(topo, base) cobre a tela; com mais argumentos é um retângulo.
int gradient(lua_State *l) {
  int n = lua_gettop(l);
  if (n <= 2)
    return gfx::gradient(l);
  lua_pushvalue(l, lua_upvalueindex(3));
  lua_insert(l, 1);
  lua_call(l, n, 0);
  return 0;
}
} // namespace

Canvas3D::Canvas3D(const std::string &folder) : vm(newLua()) {
  assets.root = folder;
  auto l = vm.get();
  openSandbox(l);
  loadApi(l);
  limitInstructions(l, limit, drawLimit);
  assets.hud.lighting = &assets.lighting;
  assets.kit = std::make_unique<draw::Toolkit>(assets.hud, folder);
  runFile(l, folder + "/draw.lua", "draw.lua error");
}
// Sem contexto OpenGL ele já liberou texturas e programas.
Canvas3D::~Canvas3D() {
  if (!SDL_GL_GetCurrentContext())
    return;
  for (auto &[key, list] : assets.meshes)
    glDeleteLists(list, 1);
  glDeleteTextures(1, &assets.bloomTexture);
  if (!assets.programs.empty()) {
    ADAM_GL(PFNGLDELETEPROGRAMPROC, glDeleteProgram);
    for (auto &[key, program] : assets.programs)
      glDeleteProgram_(program);
  }
  assets.kit->release();
  assets.textures.clear();
  assets.lighting.release();
}

Canvas3D::View Canvas3D::fit(SDL_Window *window) {
  int w = 1440, h = 810;
  SDL_GetWindowSizeInPixels(window, &w, &h);
  int vw = std::min(w, h * 16 / 9), vh = std::min(h, w * 9 / 16);
  return {(w - vw) / 2, (h - vh) / 2, vw, vh};
}
void Canvas3D::pointer(SDL_Window *window, float &x, float &y) {
  float density = SDL_GetWindowPixelDensity(window);
  auto v = fit(window);
  x = (x * density - v.x) * 960 / std::max(1, v.w);
  y = (y * density - v.y) * 540 / std::max(1, v.h);
}
void Canvas3D::pass(Display &d, const J &s, const View &v) {
  auto l = vm.get();
  auto &lighting = assets.lighting;
  limitInstructions(l, limit, drawLimit);
  lua_newtable(l);
  // Toolkit primeiro; os comandos 3D vêm depois.
  assets.kit->bind(l);
  lua_pushlightuserdata(l, &d);
  lua_pushlightuserdata(l, &assets);
  lua_getfield(l, -3, "gradient");
  lua_pushcclosure(l, gradient, 3);
  lua_setfield(l, -2, "gradient");
  lua_pushlightuserdata(l, &d);
  lua_pushlightuserdata(l, &assets);
  luaL_setfuncs(l, functions, 2);
  lua_setglobal(l, "gfx");
  glDisable(GL_BLEND);
  glDisable(GL_FOG);
  glDepthMask(GL_TRUE);
  lighting.fog(false);
  lighting.opacity = 1;
  assets.additive = false;
  if (!lighting.shadowPass) {
    lighting.light = Light{};
    glDisable(GL_SCISSOR_TEST);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glViewport(v.x, v.y, v.w, v.h);
    glScissor(v.x, v.y, v.w, v.h);
    glEnable(GL_SCISSOR_TEST);
  }
  d.overlay();
  lua_getglobal(l, "draw");
  push(l, s);
  try {
    call(l, 1, 0, "draw.lua error");
    check(assets.depth == 0, "unbalanced gfx.push");
  } catch (...) {
    glMatrixMode(GL_MODELVIEW);
    while (assets.depth > 0) {
      glPopMatrix();
      --assets.depth;
    }
    lighting.deactivate();
    throw;
  }
  lighting.deactivate();
}
void Canvas3D::draw(Display &d, const J &s) {
  auto v = fit(d.window);
  auto &lighting = assets.lighting;
  assets.hud.display = &d;
  assets.hud.pixels = std::max(1, v.w) / 960.f;
  assets.kit->frame(s);
  // A luz só é conhecida depois de draw(). Se o mapa de sombra do quadro
  // anterior não serve, o quadro é desenhado de novo.
  for (int attempt = 0; attempt < 2; ++attempt) {
    Light used = previous;
    if (used.shadows) {
      lighting.beginShadow(used);
      pass(d, s, v);
      lighting.endShadow();
    }
    pass(d, s, v);
    previous = lighting.light;
    if (!previous.shadows || previous.sameShadow(used))
      break;
  }
}
} // namespace adam::three
