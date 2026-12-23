#include "commands.hpp"
#include "gl.hpp"
#include <algorithm>
#include <cmath>

namespace adam::three::gfx {
int gradient(lua_State *l) {
  if (store(l).lighting.shadowPass)
    return 0;
  Unlit unlit(store(l).lighting);
  auto top = rgb(l, 1), bottom = rgb(l, 2);
  glBegin(GL_QUADS);
  tint(top);
  glVertex2f(0, 0);
  glVertex2f(960, 0);
  tint(bottom);
  glVertex2f(960, 540);
  glVertex2f(0, 540);
  glEnd();
  return 0;
}
// alpha(a) vale para os desenhos seguintes. alpha(1) volta ao opaco.
int alpha(lua_State *l) {
  float a = std::clamp(num(l, 1), 0.f, 1.f);
  ADAM_GL(PFNGLBLENDCOLORPROC, glBlendColor);
  store(l).lighting.opacity = a;
  if (a < 1 || store(l).additive) {
    glEnable(GL_BLEND);
    glBlendColor_(0, 0, 0, a);
    glBlendFunc(GL_CONSTANT_ALPHA,
                store(l).additive ? GL_ONE : GL_ONE_MINUS_CONSTANT_ALPHA);
    glDepthMask(GL_FALSE);
  } else {
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
  }
  return 0;
}
int blend(lua_State *l) {
  const char *modes[] = {"normal", "add", nullptr};
  store(l).additive = luaL_checkoption(l, 1, "normal", modes) == 1;
  lua_settop(l, 0);
  lua_pushnumber(l, store(l).lighting.opacity);
  return alpha(l);
}
// fog(cor, inicio, fim) mistura a cor com a distância. fog() desliga.
int fog(lua_State *l) {
  if (lua_isnoneornil(l, 1)) {
    glDisable(GL_FOG);
    store(l).lighting.fog(false);
    return 0;
  }
  auto c = rgb(l, 1);
  float color[] = {((c >> 16) & 255) / 255.f, ((c >> 8) & 255) / 255.f,
                   (c & 255) / 255.f, 1};
  glFogfv(GL_FOG_COLOR, color);
  glFogi(GL_FOG_MODE, GL_LINEAR);
  glFogf(GL_FOG_START, num(l, 2));
  glFogf(GL_FOG_END, num(l, 3));
  glEnable(GL_FOG);
  store(l).lighting.fog(true);
  return 0;
}
int disc(lua_State *l) {
  auto x = num(l, 1), y = num(l, 2), rx = num(l, 3), ry = num(l, 4);
  auto c = rgb(l, 5);
  float glow = luaL_optnumber(l, 6, 0);
  Unlit unlit(store(l).lighting);
  if (glow > 0) {
    glPushAttrib(GL_COLOR_BUFFER_BIT);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
  }
  glBegin(GL_TRIANGLE_FAN);
  tint(c, glow > 0 ? glow : 1);
  glVertex2f(x, y);
  if (glow > 0)
    tint(0);
  for (int k = 0; k <= 64; k++) {
    float a = k * 6.283185f / 64;
    glVertex2f(x + rx * cosf(a), y + ry * sinf(a));
  }
  glEnd();
  if (glow > 0)
    glPopAttrib();
  return 0;
}
int rect(lua_State *l) {
  Unlit unlit(store(l).lighting);
  screen(l).rect(num(l, 1), num(l, 2), num(l, 3), num(l, 4), rgb(l, 5));
  return 0;
}
int overlay(lua_State *l) {
  if (store(l).depth)
    return luaL_error(l, "pop before overlay");
  store(l).lighting.deactivate();
  screen(l).overlay();
  return 0;
}
} // namespace adam::three::gfx
