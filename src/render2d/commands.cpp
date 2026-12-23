#include "canvas.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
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
  if (self(l).depth) {
    auto [x, y, w, h] = area;
    draw::Mesh m;
    m.vertices = {{{x, y}, tone, {}},
                  {{x + w, y}, tone, {}},
                  {{x + w, y + h}, tone, {}},
                  {{x, y + h}, tone, {}}};
    m.index = {0, 1, 2, 0, 2, 3};
    self(l).mesh(m);
    return 0;
  }
  SDL_SetRenderDrawBlendMode(r, self(l).mode);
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
int Canvas::transform(lua_State *l) {
  auto &c = self(l);
  auto x = at(l, 1), y = at(l, 2), angle = at(l, 3), zoom = at(l, 4);
  luaL_checktype(l, 5, LUA_TFUNCTION);
  if (c.depth >= 32 || !std::isfinite(x) || !std::isfinite(y) ||
      !std::isfinite(angle) || !(zoom > 0 && zoom * c.pose.zoom <= 1024))
    return luaL_error(l, "invalid transform");
  auto before = c.pose;
  auto mode = c.mode;
  auto origin = before.apply({x, y});
  auto &p = c.pose;
  p.x = origin.x;
  p.y = origin.y;
  p.zoom *= zoom;
  p.angle += angle;
  auto rad = p.angle * std::numbers::pi_v<float> / 180;
  p.c = std::cos(rad) * p.zoom;
  p.s = std::sin(rad) * p.zoom;
  ++c.depth;
  lua_pushvalue(l, 5);
  int status = lua_pcall(l, 0, 0, 0);
  --c.depth;
  c.pose = before;
  c.mode = mode;
  if (status)
    return lua_error(l);
  return 0;
}
int Canvas::blend(lua_State *l) {
  const char *names[] = {"normal", "add", "multiply", nullptr};
  constexpr SDL_BlendMode modes[] = {SDL_BLENDMODE_BLEND, SDL_BLENDMODE_ADD,
                                     SDL_BLENDMODE_MUL};
  self(l).mode = modes[luaL_checkoption(l, 1, "normal", names)];
  return 0;
}
// Fundo opaco em coordenadas lógicas. O callback só roda na primeira
// utilização.
int Canvas::backdrop(lua_State *l) {
  auto &c = self(l);
  if (c.caching || c.depth)
    return luaL_error(l, "nested backdrop");
  size_t size;
  auto key = luaL_checklstring(l, 1, &size);
  if (!size || size > 96)
    return luaL_error(l, "invalid backdrop id");
  auto it = c.backdrops.find(key);
  if (it == c.backdrops.end()) {
    luaL_checktype(l, 2, LUA_TFUNCTION);
    if (c.backdrops.size() >= 12)
      return luaL_error(l, "backdrop limit");
    auto *target = SDL_CreateTexture(c.r, SDL_PIXELFORMAT_RGBA32,
                                     SDL_TEXTUREACCESS_TARGET, 960, 540);
    if (!target)
      return luaL_error(l, "%s", SDL_GetError());
    SDL_SetTextureBlendMode(target, SDL_BLENDMODE_NONE);
    SDL_SetTextureScaleMode(target, SDL_SCALEMODE_NEAREST);
    auto *old = SDL_GetRenderTarget(c.r);
    if (!SDL_SetRenderTarget(c.r, target)) {
      SDL_DestroyTexture(target);
      return luaL_error(l, "%s", SDL_GetError());
    }
    auto mode = c.mode;
    c.mode = SDL_BLENDMODE_BLEND;
    SDL_SetRenderDrawColor(c.r, 0, 0, 0, 255);
    SDL_RenderClear(c.r);
    c.caching = true;
    lua_pushvalue(l, 2);
    int status = lua_pcall(l, 0, 0, 0);
    c.caching = false;
    c.mode = mode;
    bool restored = SDL_SetRenderTarget(c.r, old);
    if (status || !restored) {
      SDL_DestroyTexture(target);
      if (status)
        return lua_error(l);
      return luaL_error(l, "%s", SDL_GetError());
    }
    it = c.backdrops.emplace(key, Target(target, SDL_DestroyTexture)).first;
  }
  SDL_FRect rect{0, 0, 960, 540};
  if (!SDL_RenderTexture(c.r, it->second.get(), nullptr, &rect))
    return luaL_error(l, "%s", SDL_GetError());
  return 0;
}
// Triângulos coloridos em lote: x,y,RGB por vértice.
int Canvas::triangles(lua_State *l) {
  luaL_checktype(l, 1, LUA_TTABLE);
  lua_settop(l, 2);
  int count = int(lua_rawlen(l, 1));
  if (count <= 0 || count % 9 || count > 90000)
    return luaL_error(l, "invalid triangles");
  draw::Mesh m;
  m.vertices.reserve(count / 3);
  m.index.reserve(count / 3);
  for (int i = 1; i <= count; i += 3) {
    for (int j = 0; j < 3; ++j)
      lua_rawgeti(l, 1, i + j);
    auto color = draw::color(l, -1, 2);
    m.vertices.push_back({{at(l, -3), at(l, -2)}, color, {}});
    m.index.push_back(i / 3);
    lua_pop(l, 3);
  }
  self(l).mesh(m);
  return 0;
}
void Canvas::bind(lua_State *l) {
  lua_pushglobaltable(l);
  kit->bind(l);
  lua_pop(l, 1);
  for (auto [name, fn] :
       {std::pair{"box", fill}, std::pair{"circle", circle},
        std::pair{"line", line}, std::pair{"tri", tri},
        std::pair{"sprite", sprite}, std::pair{"blend", blend},
        std::pair{"backdrop", backdrop}, std::pair{"triangles", triangles},
        std::pair{"transform", transform}}) {
    lua_pushlightuserdata(l, this);
    lua_pushcclosure(l, fn, 1);
    lua_setglobal(l, name);
  }
}
} // namespace adam
