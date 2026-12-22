#include "canvas.hpp"
#include <algorithm>
#include <utility>

namespace adam {
namespace {
SDL_FRect rect(lua_State *l, int start) {
  return {(float)luaL_checknumber(l, start),
          (float)luaL_checknumber(l, start + 1),
          (float)luaL_checknumber(l, start + 2),
          (float)luaL_checknumber(l, start + 3)};
}
float at(lua_State *l, int i) { return (float)luaL_checknumber(l, i); }
} // namespace

Canvas &Canvas::self(lua_State *l) {
  return *static_cast<Canvas *>(lua_touserdata(l, lua_upvalueindex(1)));
}
int Canvas::fill(lua_State *l) {
  auto r = self(l).r;
  auto area = rect(l, 1);
  auto tone = draw::color(l, 5, 6);
  SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
  SDL_SetRenderDrawColorFloat(r, tone.r, tone.g, tone.b, tone.a);
  SDL_RenderFillRect(r, &area);
  return 0;
}
// tri(x1,y1, x2,y2, x3,y3, cor [, alfa])
// Sem borda suavizada: triângulos vizinhos não podem deixar emenda.
int Canvas::tri(lua_State *l) {
  auto c = draw::color(l, 7, 8);
  draw::Mesh m;
  for (int k = 1; k < 7; k += 2)
    m.vertices.push_back({{at(l, k), at(l, k + 1)}, c, {}});
  m.index = {0, 1, 2};
  self(l).mesh(m);
  return 0;
}
// circle(x,y,raio,cor [, alfa])
int Canvas::circle(lua_State *l) {
  auto &self_ = self(l);
  auto area = draw::circle(at(l, 1), at(l, 2), at(l, 3));
  auto c = draw::color(l, 4, 5);
  self_.mesh(draw::fill(area, {c, c}, self_.kit->fringe()));
  return 0;
}
// line(x1,y1,x2,y2,cor [, largura [, alfa]])
int Canvas::line(lua_State *l) {
  auto &self_ = self(l);
  draw::Points p{{at(l, 1), at(l, 2)}, {at(l, 3), at(l, 4)}};
  auto c = draw::color(l, 5, 7);
  float width = float(luaL_optnumber(l, 6, 1));
  self_.mesh(draw::stroke(p, false, width, c, self_.kit->fringe()));
  return 0;
}
// sprite(chave,x,y,w,h [,tinta, sx,sy,sw,sh, graus, espelho, alfa])
int Canvas::sprite(lua_State *l) {
  auto &c = self(l);
  auto name = luaL_checkstring(l, 1);
  auto *image = c.kit->declared(name);
  if (!image)
    return luaL_error(l, "unknown sprite: %s", name);
  draw::Quad q;
  q.area = rect(l, 2);
  auto tint = luaL_optinteger(l, 6, 0xffffff);
  q.source = {0, 0, float(image->w), float(image->h)};
  if (lua_gettop(l) >= 10)
    q.source = rect(l, 7);
  q.angle = luaL_optnumber(l, 11, 0);
  q.flip = lua_toboolean(l, 12);
  auto alpha = luaL_optinteger(l, 13, 255);
  q.tint = {((tint >> 16) & 255) / 255.f, ((tint >> 8) & 255) / 255.f,
            (tint & 255) / 255.f, std::clamp<int>(int(alpha), 0, 255) / 255.f};
  c.quad(*image, q);
  return 0;
}
void Canvas::bind(lua_State *l) {
  lua_pushglobaltable(l);
  kit->bind(l);
  lua_pop(l, 1);
  for (auto [name, fn] : {std::pair{"box", fill}, std::pair{"circle", circle},
                          std::pair{"line", line}, std::pair{"tri", tri},
                          std::pair{"sprite", sprite}}) {
    lua_pushlightuserdata(l, this);
    lua_pushcclosure(l, fn, 1);
    lua_setglobal(l, name);
  }
}
} // namespace adam
