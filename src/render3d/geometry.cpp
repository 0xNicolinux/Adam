#include "commands.hpp"
#include <string_view>

namespace adam::three::gfx {
int push(lua_State *l) {
  auto &a = store(l);
  if (a.depth >= 24)
    return luaL_error(l, "gfx.push limit");
  glMatrixMode(GL_MODELVIEW);
  glPushMatrix();
  ++a.depth;
  return 0;
}
int pop(lua_State *l) {
  auto &a = store(l);
  if (!a.depth)
    return luaL_error(l, "gfx.pop without push");
  glMatrixMode(GL_MODELVIEW);
  glPopMatrix();
  --a.depth;
  return 0;
}
int translate(lua_State *l) {
  auto v = vec(l, 1);
  glTranslatef(v.x, v.y, v.z);
  return 0;
}
int rotate(lua_State *l) {
  auto v = vec(l, 1);
  glRotatef(v.z, 0, 0, 1);
  glRotatef(v.y, 0, 1, 0);
  glRotatef(v.x, 1, 0, 0);
  return 0;
}
int mesh(lua_State *l) {
  auto &a = store(l);
  size_t len;
  const char *key = luaL_checklstring(l, 1, &len);
  if (!len || len > 96 || std::string_view(key).size() != len)
    return luaL_error(l, "invalid mesh id");
  if (auto it = a.meshes.find(key); it != a.meshes.end()) {
    glCallList(it->second);
    return 0;
  }
  luaL_checktype(l, 2, LUA_TTABLE);
  auto n = lua_rawlen(l, 2);
  bool colors = lua_istable(l, 3);
  if (!n || n % 3 || n > 300000 || a.vertices + n > 1500000 ||
      a.meshes.size() >= 4096 || (colors && lua_rawlen(l, 3) != n))
    return luaL_error(l, "invalid mesh size or budget");
  unsigned solid = colors ? 0 : luaL_optinteger(l, 3, 0xffffff);
  // Valide antes de abrir a lista GL: erros Lua não podem interromper glBegin.
  auto vertex = [&](size_t i) {
    lua_rawgeti(l, 2, i);
    luaL_checktype(l, -1, LUA_TTABLE);
    V p;
    for (int k = 0; k < 3; k++) {
      lua_rawgeti(l, -1, k + 1);
      p[k] = num(l, -1);
      lua_pop(l, 1);
    }
    lua_pop(l, 1);
    return p;
  };
  auto color = [&](size_t i) {
    if (!colors)
      return solid;
    lua_rawgeti(l, 3, i);
    auto c = rgb(l, -1);
    lua_pop(l, 1);
    return c;
  };
  for (size_t i = 1; i <= n; ++i) {
    vertex(i);
    color(i);
  }
  unsigned list = glGenLists(1);
  if (!list)
    return luaL_error(l, "mesh allocation failed");
  glNewList(list, GL_COMPILE);
  glBegin(GL_TRIANGLES);
  for (size_t i = 1; i <= n; i += 3) {
    V p[] = {vertex(i), vertex(i + 1), vertex(i + 2)};
    auto normal = glm::cross(p[1] - p[0], p[2] - p[0]);
    if (glm::length(normal) > 0)
      normal = glm::normalize(normal);
    glNormal3fv(&normal.x);
    for (int k = 0; k < 3; ++k) {
      tint(color(i + k));
      glVertex3fv(&p[k].x);
    }
  }
  glEnd();
  glEndList();
  a.meshes.emplace(key, list);
  a.vertices += n;
  glCallList(list);
  return 0;
}
} // namespace adam::three::gfx
