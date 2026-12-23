#include "commands.hpp"
#include "texture.hpp"
#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

namespace adam::three::gfx {
int camera(lua_State *l) {
  if (store(l).depth)
    return luaL_error(l, "pop before camera");
  auto eye = vec(l, 1), target = vec(l, 4);
  float span = num(l, 7);
  if (span <= 0 || glm::length(glm::cross(target - eye, V(0, 1, 0))) < .001f)
    return luaL_error(l, "invalid camera");
  auto &lighting = store(l).lighting;
  lighting.deactivate();
  glEnable(GL_DEPTH_TEST);
  glMatrixMode(GL_PROJECTION);
  glLoadIdentity();
  if (lua_toboolean(l, 8)) {
    if (span >= 179)
      return luaL_error(l, "invalid vertical field of view");
    glLoadMatrixf(glm::value_ptr(
        glm::perspective(glm::radians(span), 16.f / 9, .05f, 1000.f)));
  } else
    glOrtho(-span * 8 / 9, span * 8 / 9, -span / 2, span / 2, .01, 1000);
  glMatrixMode(GL_MODELVIEW);
  auto view = glm::lookAt(eye, target, V(0, 1, 0));
  glLoadMatrixf(glm::value_ptr(view));
  lighting.camera(view, target);
  return 0;
}
int line(lua_State *l) {
  Unlit unlit(store(l).lighting);
  screen(l).line(vec(l, 1), vec(l, 4), rgb(l, 7));
  return 0;
}
namespace {
struct Surface {
  unsigned color = 0xffffff;
  float tile = 0, angle = 0;
  bool unlit = false;
  const draw::Image *texture = nullptr;
};
// {texture=, tile=, angle=, unlit=, filter=}
void options(lua_State *l, int i, Surface &s) {
  if (!lua_istable(l, i))
    return;
  auto number = [&](const char *name, float &out) {
    lua_getfield(l, i, name);
    if (!lua_isnil(l, -1))
      out = num(l, lua_gettop(l));
    lua_pop(l, 1);
  };
  number("tile", s.tile);
  number("angle", s.angle);
  lua_getfield(l, i, "unlit");
  s.unlit = lua_toboolean(l, -1);
  lua_getfield(l, i, "filter");
  bool nearest =
      !lua_isnil(l, -1) && std::string(luaL_checkstring(l, -1)) == "nearest";
  bool chosen = !lua_isnil(l, -1);
  lua_getfield(l, i, "texture");
  if (!lua_isnil(l, -1)) {
    std::string name = luaL_checkstring(l, -1);
    try {
      auto &kit = *store(l).kit;
      s.texture = chosen ? &kit.image(name, !nearest) : &kit.image(name);
    } catch (const std::exception &e) {
      luaL_error(l, "%s", e.what());
    }
  }
  lua_pop(l, 3);
}
// Uma face do paralelepípedo. u e v são os eixos da textura (v desce).
void face(lua_State *l, const Surface &s, V size, V n, V u, V v, float legacy) {
  V half = size * .5f;
  float w = std::abs(glm::dot(u, size)), h = std::abs(glm::dot(v, size));
  float ru = s.tile > 0 ? w / s.tile : 1, rv = s.tile > 0 ? h / s.tile : 1;
  const int corner[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
  for (auto &k : corner) {
    V p = (n + u * float(k[0]) + v * float(k[1])) * half;
    shade(l, s.color, n, s.unlit ? 1 : legacy);
    glTexCoord2f((k[0] + 1) * ru / 2, (k[1] + 1) * rv / 2);
    glVertex3fv(glm::value_ptr(p));
  }
}
void solid(lua_State *l, const Surface &s, V center, V size, bool top) {
  auto &lighting = store(l).lighting;
  bool was = lighting.active;
  if (s.unlit)
    lighting.deactivate();
  if (s.texture) {
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, GLuint(s.texture->handle));
    lighting.textured(true);
  }
  glPushMatrix();
  glTranslatef(center.x, center.y, center.z);
  glRotatef(s.angle, 0, 1, 0);
  glBegin(GL_QUADS);
  if (top)
    face(l, s, size, {0, 1, 0}, {1, 0, 0}, {0, 0, 1}, 1);
  else {
    face(l, s, size, {1, 0, 0}, {0, 0, -1}, {0, -1, 0}, .72f);
    face(l, s, size, {-1, 0, 0}, {0, 0, 1}, {0, -1, 0}, .72f);
    face(l, s, size, {0, 1, 0}, {1, 0, 0}, {0, 0, 1}, 1);
    face(l, s, size, {0, -1, 0}, {1, 0, 0}, {0, 0, -1}, .46f);
    face(l, s, size, {0, 0, 1}, {1, 0, 0}, {0, -1, 0}, .9f);
    face(l, s, size, {0, 0, -1}, {-1, 0, 0}, {0, -1, 0}, .9f);
  }
  glEnd();
  glPopMatrix();
  if (s.texture) {
    glDisable(GL_TEXTURE_2D);
    lighting.textured(false);
  }
  if (s.unlit && was)
    lighting.activate();
}
} // namespace
// box(x,y,z, largura,altura,profundidade, cor [, giro | opções] [, opções])
int box(lua_State *l) {
  auto p = vec(l, 1), size = vec(l, 4);
  Surface s;
  s.color = rgb(l, 7);
  if (lua_istable(l, 8))
    options(l, 8, s);
  else {
    s.angle = luaL_optnumber(l, 8, 0);
    options(l, 9, s);
  }
  solid(l, s, p, size, false);
  return 0;
}
// plane(x,y,z, largura,profundidade, cor [, opções]): retângulo horizontal.
int plane(lua_State *l) {
  auto p = vec(l, 1);
  V size(num(l, 4), 0, num(l, 5));
  Surface s;
  s.color = rgb(l, 6);
  options(l, 7, s);
  solid(l, s, p, size, true);
  return 0;
}
// billboard(nome, x,y,z, largura,altura [, {alpha,tint,flip,src,anchor,
// upright,lit,filter}]): imagem virada para a câmera.
int billboard(lua_State *l) {
  std::string name = luaL_checkstring(l, 1);
  auto p = vec(l, 2);
  float w = num(l, 5), h = num(l, 6);
  auto &lighting = store(l).lighting;
  float alpha = 1, src[4]{};
  unsigned color = 0xffffff;
  bool flip = false, upright = true, lit = false, center = false,
       region = false;
  int filter = -1;
  if (lua_istable(l, 7)) {
    auto get = [&](const char *key) {
      lua_getfield(l, 7, key);
      return !lua_isnil(l, -1);
    };
    if (get("alpha"))
      alpha = std::clamp(num(l, lua_gettop(l)), 0.f, 1.f);
    if (get("tint"))
      color = rgb(l, -1);
    if (get("flip"))
      flip = lua_toboolean(l, -1);
    if (get("upright"))
      upright = lua_toboolean(l, -1);
    if (get("lit"))
      lit = lua_toboolean(l, -1);
    if (get("anchor"))
      center = std::string(luaL_checkstring(l, -1)) == "center";
    if (get("filter"))
      filter = std::string(luaL_checkstring(l, -1)) != "nearest";
    if (get("src")) {
      luaL_checktype(l, -1, LUA_TTABLE);
      int t = lua_gettop(l);
      for (int k = 0; k < 4; ++k) {
        lua_rawgeti(l, t, k + 1);
        src[k] = num(l, lua_gettop(l));
        lua_pop(l, 1);
      }
      region = true;
    }
  }
  const draw::Image *image = nullptr;
  try {
    auto &kit = *store(l).kit;
    image = filter < 0 ? &kit.image(name) : &kit.image(name, filter != 0);
  } catch (const std::exception &e) {
    return luaL_error(l, "%s", e.what());
  }
  float u0 = 0, v0 = 0, u1 = 1, v1 = 1;
  if (region) {
    u0 = src[0] / image->w, v0 = src[1] / image->h;
    u1 = (src[0] + src[2]) / image->w, v1 = (src[1] + src[3]) / image->h;
  }
  if (flip)
    std::swap(u0, u1);
  const auto &m = lighting.view;
  V right(m[0][0], m[1][0], m[2][0]), up(m[0][1], m[1][1], m[2][1]);
  // No passo de sombra o cartão encara a luz e projeta a silhueta inteira.
  V toLight = lighting.light.direction;
  if (lighting.shadowPass && upright &&
      glm::length(V(toLight.x, 0, toLight.z)) > 1e-3f)
    right = V(toLight.z, 0, -toLight.x);
  if (upright) {
    right = glm::normalize(V(right.x, 0, right.z));
    up = V(0, 1, 0);
  }
  V base = p - up * (center ? h / 2 : 0.f), side = right * (w / 2);
  // Sob luz, a imagem clareia como o chão, de qualquer lado que se olhe.
  V normal(0, 1, 0);
  bool was = lighting.active;
  if (!lit)
    lighting.deactivate();
  glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  glEnable(GL_TEXTURE_2D);
  glBindTexture(GL_TEXTURE_2D, GLuint(image->handle));
  lighting.textured(true);
  // Receber a própria sombra cortaria a imagem ao meio.
  lighting.receive(false);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA,
              store(l).additive ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
  glEnable(GL_ALPHA_TEST);
  glAlphaFunc(GL_GREATER, lighting.shadowPass ? .5f : .02f);
  glBegin(GL_QUADS);
  glNormal3fv(&normal.x);
  glColor4f(((color >> 16) & 255) / 255.f, ((color >> 8) & 255) / 255.f,
            (color & 255) / 255.f, alpha * lighting.opacity);
  const float corner[4][4] = {
      {-1, 1, u0, v0}, {1, 1, u1, v0}, {1, 0, u1, v1}, {-1, 0, u0, v1}};
  for (auto &k : corner) {
    V q = base + side * k[0] + up * (h * k[1]);
    glTexCoord2f(k[2], k[3]);
    glVertex3fv(glm::value_ptr(q));
  }
  glEnd();
  glPopAttrib();
  lighting.textured(false);
  lighting.receive(true);
  if (!lit && was)
    lighting.activate();
  return 0;
}
// light{direction={x,y,z}, color=, intensity=, ambient=, ambient_color=,
// shadows=, shadow_strength=, shadow_area=, shadow_center={x,y,z},
// shadow_size=}. Sem tabela volta ao sombreamento padrão.
int light(lua_State *l) {
  auto &lighting = store(l).lighting;
  if (lighting.shadowPass)
    return 0;
  Light out;
  if (lua_istable(l, 1)) {
    out.custom = true;
    auto number = [&](const char *key, float other, float lo, float hi) {
      lua_getfield(l, 1, key);
      float v = lua_isnil(l, -1) ? other : num(l, lua_gettop(l));
      lua_pop(l, 1);
      return std::clamp(v, lo, hi);
    };
    auto color = [&](const char *key, V &target) {
      lua_getfield(l, 1, key);
      if (!lua_isnil(l, -1)) {
        auto c = rgb(l, -1);
        target = V((c >> 16) & 255, (c >> 8) & 255, c & 255) / 255.f;
      }
      lua_pop(l, 1);
    };
    auto triple = [&](const char *key, V &target) {
      lua_getfield(l, 1, key);
      bool given = !lua_isnil(l, -1);
      if (given) {
        luaL_checktype(l, -1, LUA_TTABLE);
        int t = lua_gettop(l);
        for (int k = 0; k < 3; ++k) {
          lua_rawgeti(l, t, k + 1);
          target[k] = num(l, lua_gettop(l));
          lua_pop(l, 1);
        }
      }
      lua_pop(l, 1);
      return given;
    };
    if (triple("direction", out.direction)) {
      if (glm::length(out.direction) < 1e-4f)
        return luaL_error(l, "light direction cannot be zero");
      out.direction = glm::normalize(out.direction);
    }
    color("color", out.color);
    color("ambient_color", out.ambient);
    out.intensity = number("intensity", out.intensity, 0, 8);
    out.ambientLevel = number("ambient", out.ambientLevel, 0, 8);
    out.strength = number("shadow_strength", out.strength, 0, 1);
    out.area = number("shadow_area", out.area, 1, 2000);
    out.hasCenter = triple("shadow_center", out.center);
    out.size = int(number("shadow_size", float(out.size), 256, 4096));
    lua_getfield(l, 1, "shadows");
    out.shadows = lua_toboolean(l, -1);
    lua_pop(l, 1);
  }
  lighting.light = out;
  // Depois de gfx.camera a luz passa a valer de imediato.
  if (lighting.active) {
    if (out.custom)
      lighting.apply();
    else
      lighting.deactivate();
  } else if (out.custom && glIsEnabled(GL_DEPTH_TEST))
    lighting.activate();
  return 0;
}
int ball(lua_State *l) {
  auto p = vec(l, 1), r = vec(l, 4);
  auto c = rgb(l, 7);
  int n = int(luaL_optinteger(l, 8, 16));
  if (n < 4 || n > 48)
    return luaL_error(l, "sphere detail 4..48");
  glPushMatrix();
  glTranslatef(p.x, p.y, p.z);
  glScalef(r.x, r.y, r.z);
  for (int a = 0; a < n / 2; a++) {
    glBegin(GL_TRIANGLE_STRIP);
    for (int b = 0; b <= n; b++)
      for (int j : {0, 1}) {
        float phi = (a + j) * 3.141593f / (n / 2) - 1.570796f,
              t = b * 6.283185f / n;
        V v(cosf(t) * cosf(phi), sinf(phi), sinf(t) * cosf(phi));
        float light = glm::dot(v, sun);
        float rim = std::max(0.f, glm::dot(v, V(.65, .35, -.68)));
        shade(l, c, v, .55f + .56f * std::max(0.f, light) + .46f * rim);
        glVertex3fv(glm::value_ptr(v));
      }
    glEnd();
  }
  glPopMatrix();
  return 0;
}
// cylinder(x,y,z, raio,altura, cor [, lados [, raio do topo]])
int cylinder(lua_State *l) {
  auto p = vec(l, 1);
  float r = num(l, 4), h = num(l, 5);
  auto c = rgb(l, 6);
  int n = int(luaL_optinteger(l, 7, 20));
  float top = luaL_optnumber(l, 8, r);
  if (n < 3 || n > 64)
    return luaL_error(l, "cylinder sides 3..64");
  auto point = [&](int k, float radius, float y) {
    float a = k * 6.283185f / n;
    glVertex3f(p.x + radius * cosf(a), y, p.z + radius * sinf(a));
  };
  float slope = h != 0 ? (r - top) / h : 0;
  auto normal = [&](int k) {
    float a = k * 6.283185f / n;
    return V(cosf(a), slope, sinf(a));
  };
  bool lit = store(l).lighting.active;
  glBegin(GL_QUADS);
  for (int k = 0; k < n; k++) {
    float a = (k + .5f) * 6.283185f / n;
    float light =
        .55f + .5f * std::max(0.f, glm::dot(V(cosf(a), 0, sinf(a)), sun));
    // Sob gfx.light as normais por vértice alisam a lateral.
    const int corner[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    for (auto &q : corner) {
      shade(l, c, lit && n > 8 ? normal(k + q[0]) : normal(k) + normal(k + 1),
            light);
      point(k + q[0], q[1] ? top : r, p.y + (q[1] ? h : -h) / 2);
    }
  }
  glEnd();
  for (int side : {1, -1}) {
    glBegin(GL_TRIANGLE_FAN);
    shade(l, c, V(0, side, 0), side > 0 ? 1.05f : .45f);
    glVertex3f(p.x, p.y + side * h / 2, p.z);
    for (int k = 0; k <= n; k++)
      point(k, side > 0 ? top : r, p.y + side * h / 2);
    glEnd();
  }
  return 0;
}
} // namespace adam::three::gfx
