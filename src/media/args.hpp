#pragma once
#include "canvas.hpp"
#include <algorithm>
#include <cmath>

// Argumentos dos comandos de draw.lua, compartilhados por commands.cpp e effects.cpp.
namespace adam {
// --- Leitura dos argumentos
inline float num(lua_State *l, int i) {
  const double v = luaL_checknumber(l, i);
  if (!std::isfinite(v) || std::abs(v) > 1e7)
    luaL_argerror(l, i, "número fora do limite");
  return float(v);
}
inline float num(lua_State *l, int i, float other) {
  return lua_isnoneornil(l, i) ? other : num(l, i);
}
inline SDL_FColor rgb(lua_State *l, int i, float alpha) {
  const auto c = std::uint32_t(luaL_checkinteger(l, i));
  return {float((c >> 16) & 255) / 255, float((c >> 8) & 255) / 255, float(c & 255) / 255,
          std::clamp(alpha, 0.f, 1.f)};
}
inline std::string str(lua_State *l, int i, size_t limit) {
  size_t size;
  const char *text = luaL_checklstring(l, i, &size);
  if (size > limit)
    luaL_argerror(l, i, "texto grande demais");
  return {text, size};
}
// Campos opcionais da tabela de opções no índice t.
template <class T, class Read> T field(lua_State *l, int t, const char *name, T other, Read read) {
  if (!lua_istable(l, t))
    return other;
  if (lua_getfield(l, t, name) != LUA_TNIL)
    other = read(lua_gettop(l));
  lua_pop(l, 1);
  return other;
}
inline float field(lua_State *l, int t, const char *name, float other) {
  return field(l, t, name, other, [&](int i) { return num(l, i); });
}
inline std::string field(lua_State *l, int t, const char *name, const char *other) {
  return field(l, t, name, std::string(other), [&](int i) { return str(l, i, 200); });
}
inline SDL_FColor tint(lua_State *l, int t, const char *name, SDL_FColor other) {
  return field(l, t, name, other, [&](int i) { return rgb(l, i, other.a); });
}
inline int choice(const std::string &value, std::initializer_list<const char *> names) {
  int n = 0;
  std::string all;
  for (const char *name : names) {
    if (value == name)
      return n;
    all += (n++ ? ", " : "") + std::string(name);
  }
  fail("opção desconhecida: " + value + " (use " + all + ")");
}
// Uma cor ou {from=, to=, angle=}.
inline Paint paint(lua_State *l, int i, float alpha) {
  Paint p;
  if (!lua_istable(l, i)) {
    p.from = p.to = rgb(l, i, alpha);
    return p;
  }
  p.from = tint(l, i, "from", {1, 1, 1, std::clamp(alpha, 0.f, 1.f)});
  p.to = tint(l, i, "to", {0, 0, 0, p.from.a});
  p.angle = field(l, i, "angle", 90.f);
  return p;
}
// {x1,y1, x2,y2, ...}
inline Points points(lua_State *l, int i) {
  luaL_checktype(l, i, LUA_TTABLE);
  const int n = int(lua_rawlen(l, i));
  if (n % 2 || n > 8192)
    luaL_argerror(l, i, "os pontos são uma lista {x1,y1,x2,y2,...} de até 4096 pontos");
  Points p(size_t(n / 2));
  for (int k = 0; k < n; k += 2) {
    lua_rawgeti(l, i, k + 1);
    lua_rawgeti(l, i, k + 2);
    p[size_t(k / 2)] = {num(l, -2), num(l, -1)};
    lua_pop(l, 2);
  }
  return p;
}
inline TextStyle style(lua_State *l, int i) {
  TextStyle s;
  if (lua_isnumber(l, i))
    s.size = num(l, i);
  else if (!lua_isnoneornil(l, i)) {
    luaL_checktype(l, i, LUA_TTABLE);
    s.size = field(l, i, "size", 24.f);
    s.font = field(l, i, "font", "sans");
    s.wrap = int(std::clamp(field(l, i, "width", 0.f), 0.f, 1e5f));
    s.align = choice(field(l, i, "align", "left"), {"left", "center", "right"});
  }
  if (s.size < 4)
    fail("o tamanho do texto é em pixels e vai de 4 para cima");
  return s;
}
template <class T> struct Restore {
  T &target, before;
  explicit Restore(T &t) : target(t), before(t) {}
  ~Restore() { target = before; }
};
inline Canvas &self(lua_State *l) {
  return *static_cast<Canvas *>(lua_touserdata(l, lua_upvalueindex(1)));
}
} // namespace adam
