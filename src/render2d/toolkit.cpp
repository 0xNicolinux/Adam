#include "toolkit.hpp"
#include "assets/names.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace adam::draw {
namespace {
float at(lua_State *l, int i) {
  double x = luaL_checknumber(l, i);
  if (!std::isfinite(x) || std::abs(x) > 1e7)
    luaL_error(l, "invalid coordinate");
  return float(x);
}
SDL_FColor rgb(unsigned c, float a) {
  return {((c >> 16) & 255) / 255.f, ((c >> 8) & 255) / 255.f,
          (c & 255) / 255.f, std::clamp(a, 0.f, 1.f)};
}
// Campos opcionais de uma tabela de opções.
double field(lua_State *l, int t, const char *name, double other) {
  if (!lua_istable(l, t))
    return other;
  lua_getfield(l, t, name);
  double v = lua_isnil(l, -1) ? other : luaL_checknumber(l, -1);
  lua_pop(l, 1);
  if (!std::isfinite(v))
    luaL_error(l, "invalid %s", name);
  return v;
}
std::string word(lua_State *l, int t, const char *name, const char *other) {
  if (!lua_istable(l, t))
    return other;
  lua_getfield(l, t, name);
  std::string v = lua_isnil(l, -1) ? other : luaL_checkstring(l, -1);
  lua_pop(l, 1);
  return v;
}
bool flag(lua_State *l, int t, const char *name) {
  if (!lua_istable(l, t))
    return false;
  lua_getfield(l, t, name);
  bool v = lua_toboolean(l, -1);
  lua_pop(l, 1);
  return v;
}
int choice(lua_State *l, const std::string &v, const char *a, const char *b,
           const char *c) {
  if (v == a)
    return 0;
  if (v == b)
    return 1;
  if (v == c)
    return 2;
  return luaL_error(l, "invalid alignment: %s", v.c_str());
}
text::Style style(lua_State *l, int t, float scale) {
  text::Style s;
  s.font = word(l, t, "font", "sans");
  s.size = float(field(l, t, "size", 24)) * scale;
  s.wrap = int(std::clamp(field(l, t, "width", 0) * scale, 0., 1e5));
  s.align = choice(l, word(l, t, "align", "left"), "left", "center", "right");
  return s;
}
// Cor lisa ou {from=, to=, angle=}.
Paint paint(lua_State *l, int i, float alpha) {
  Paint p;
  if (lua_istable(l, i)) {
    p.from = rgb(unsigned(field(l, i, "from", 0xffffff)), alpha);
    p.to = rgb(unsigned(field(l, i, "to", 0)), alpha);
    p.angle = float(field(l, i, "angle", 90));
  } else
    p.from = p.to = rgb(unsigned(luaL_checkinteger(l, i)), alpha);
  return p;
}
// {x1,y1,x2,y2,...}
Points points(lua_State *l, int i) {
  luaL_checktype(l, i, LUA_TTABLE);
  int n = int(lua_rawlen(l, i));
  if (n % 2 || n > 4096)
    luaL_error(l, "points are a flat list {x1,y1,x2,y2,...} up to 2048");
  Points p;
  for (int k = 1; k <= n; k += 2) {
    lua_rawgeti(l, i, k);
    lua_rawgeti(l, i, k + 1);
    p.push_back({at(l, -2), at(l, -1)});
    lua_pop(l, 2);
  }
  return p;
}
Toolkit &self(lua_State *l) {
  return *static_cast<Toolkit *>(lua_touserdata(l, lua_upvalueindex(1)));
}
float alphaAt(lua_State *l, int i) { return float(luaL_optnumber(l, i, 1)); }

// text(x,y,texto,cor [,escala]) ou text(x,y,texto,cor,{size=,font=,...})
int text(lua_State *l) {
  float x = at(l, 1), y = at(l, 2);
  size_t len;
  auto str = luaL_checklstring(l, 3, &len);
  auto c = unsigned(luaL_checkinteger(l, 4));
  if (len > 4096)
    return luaL_error(l, "invalid text size");
  if (lua_istable(l, 5)) {
    self(l).drawText(x, y, str, c, l, 5);
    return 0;
  }
  int k = int(luaL_optnumber(l, 5, 2));
  if (k < 1 || k > 20)
    return luaL_error(l, "invalid text size");
  self(l).backend.pixelText(x, y, str, c, k);
  return 0;
}
// measure(texto [, escala | opções]) -> largura, altura
int measure(lua_State *l) {
  size_t len;
  auto str = luaL_checklstring(l, 1, &len);
  if (len > 4096)
    return luaL_error(l, "invalid text size");
  if (lua_istable(l, 2)) {
    self(l).measure(l, str, 2);
    return 2;
  }
  int k = int(luaL_optnumber(l, 2, 2)), glyphs = 0;
  for (size_t i = 0; i < len; ++i)
    glyphs += (str[i] & 0xc0) != 0x80;
  lua_pushinteger(l, 8 * k * glyphs);
  lua_pushinteger(l, 8 * k);
  return 2;
}
// image(nome, x,y [,w,h [,{alpha,tint,angle,flip,src={x,y,w,h},filter}]])
int image(lua_State *l) {
  auto &t = self(l);
  std::string name = luaL_checkstring(l, 1);
  auto filter = word(l, 6, "filter", "");
  if (!filter.empty() && filter != "linear" && filter != "nearest")
    return luaL_error(l, "filter is linear or nearest");
  auto &img = filter.empty() ? t.image(name)
                             : t.image(name, filter == "linear");
  Quad q;
  q.source = {0, 0, float(img.w), float(img.h)};
  if (lua_istable(l, 6)) {
    lua_getfield(l, 6, "src");
    if (!lua_isnil(l, -1)) {
      luaL_checktype(l, -1, LUA_TTABLE);
      int src = lua_gettop(l);
      float v[4];
      for (int k = 0; k < 4; ++k) {
        constexpr const char *fields[] = {"x", "y", "w", "h"};
        if (lua_rawlen(l, src) == 0)
          lua_getfield(l, src, fields[k]);
        else
          lua_rawgeti(l, src, k + 1);
        v[k] = at(l, -1);
        lua_pop(l, 1);
      }
      q.source = {v[0], v[1], v[2], v[3]};
    }
    lua_pop(l, 1);
  }
  float aspect = q.source.h ? q.source.w / q.source.h : 1;
  q.area = {at(l, 2), at(l, 3), 0, 0};
  bool hasW = !lua_isnoneornil(l, 4), hasH = !lua_isnoneornil(l, 5);
  q.area.w = hasW ? at(l, 4) : hasH ? at(l, 5) * aspect : q.source.w;
  q.area.h = hasH ? at(l, 5) : hasW ? q.area.w / aspect : q.source.h;
  q.tint = rgb(unsigned(field(l, 6, "tint", 0xffffff)),
               float(field(l, 6, "alpha", 1)));
  q.angle = field(l, 6, "angle", 0);
  q.flip = flag(l, 6, "flip");
  t.backend.quad(img, q);
  return 0;
}
int imageSize(lua_State *l) {
  auto &img = self(l).image(luaL_checkstring(l, 1));
  lua_pushinteger(l, img.w);
  lua_pushinteger(l, img.h);
  return 2;
}
// polygon(pontos, cor|degradê [,alfa])
int polygon(lua_State *l) {
  auto &t = self(l);
  t.backend.mesh(fill(points(l, 1), paint(l, 2, alphaAt(l, 3)), t.fringe()));
  return 0;
}
// outline(pontos, cor [,largura [,alfa [,aberto]]])
int outline(lua_State *l) {
  auto &t = self(l);
  auto c = color(l, 2, 4);
  float width = float(luaL_optnumber(l, 3, 1));
  t.backend.mesh(
      stroke(points(l, 1), !lua_toboolean(l, 5), width, c, t.fringe()));
  return 0;
}
// round_box(x,y,w,h,raio, cor|degradê [,alfa])
int roundFill(lua_State *l) {
  auto &t = self(l);
  auto area = roundBox(at(l, 1), at(l, 2), at(l, 3), at(l, 4), at(l, 5));
  t.backend.mesh(fill(area, paint(l, 6, alphaAt(l, 7)), t.fringe()));
  return 0;
}
// round_frame(x,y,w,h,raio, cor [,largura [,alfa]])
int roundFrame(lua_State *l) {
  auto &t = self(l);
  auto area = roundBox(at(l, 1), at(l, 2), at(l, 3), at(l, 4), at(l, 5));
  auto c = color(l, 6, 8);
  t.backend.mesh(stroke(area, true, float(luaL_optnumber(l, 7, 1)), c,
                        t.fringe()));
  return 0;
}
// ring(x,y,raio, cor [,largura [,alfa]])
int ring(lua_State *l) {
  auto &t = self(l);
  auto area = circle(at(l, 1), at(l, 2), at(l, 3));
  auto c = color(l, 4, 6);
  t.backend.mesh(stroke(area, true, float(luaL_optnumber(l, 5, 1)), c,
                        t.fringe()));
  return 0;
}
// gradient(x,y,w,h, de, para [,ângulo [,alfa]])
int gradient(lua_State *l) {
  auto &t = self(l);
  auto area = roundBox(at(l, 1), at(l, 2), at(l, 3), at(l, 4), 0);
  float alpha = alphaAt(l, 8);
  Paint p{color(l, 5), color(l, 6), float(luaL_optnumber(l, 7, 90))};
  p.from.a = p.to.a = std::clamp(alpha, 0.f, 1.f);
  t.backend.mesh(fill(area, p, 0));
  return 0;
}
// Erros de C++ viram erros de Lua.
template <lua_CFunction f> int guard(lua_State *l) {
  try {
    return f(l);
  } catch (const std::exception &e) {
    lua_pushstring(l, e.what());
  }
  return lua_error(l);
}
const luaL_Reg functions[] = {{"text", guard<text>},
                              {"measure", guard<measure>},
                              {"image", guard<image>},
                              {"image_size", guard<imageSize>},
                              {"polygon", guard<polygon>},
                              {"outline", guard<outline>},
                              {"round_box", guard<roundFill>},
                              {"round_frame", guard<roundFrame>},
                              {"ring", guard<ring>},
                              {"gradient", guard<gradient>},
                              {nullptr, nullptr}};
} // namespace

SDL_FColor color(lua_State *l, int colorAt, int alphaAt) {
  float a = alphaAt ? float(luaL_optnumber(l, alphaAt, 1)) : 1;
  return rgb(unsigned(luaL_checkinteger(l, colorAt)), a);
}

Toolkit::Toolkit(Backend &backend, std::filesystem::path root)
    : backend(backend), root(std::move(root)) {}
text::Fonts &Toolkit::font() {
  if (!fonts)
    fonts = std::make_unique<text::Fonts>(root / "assets");
  return *fonts;
}
void Toolkit::bind(lua_State *l) {
  lua_pushlightuserdata(l, this);
  luaL_setfuncs(l, functions, 1);
}
void Toolkit::frame(const J &state) {
  linear = state.get("filter", "linear").asString() != "nearest";
  antialias = state.get("antialias", true).asBool();
  assets.clear();
  if (state.isMember("assets"))
    for (auto &key : state["assets"].getMemberNames())
      assets[key] = state["assets"][key].asString();
  ++count;
  // Textos que mudam (placar, relógio) não acumulam texturas.
  if (texts.size() > 128)
    std::erase_if(texts, [&](auto &entry) {
      if (entry.second.used + 1 >= count)
        return false;
      backend.release(entry.second.image.handle);
      return true;
    });
}
void Toolkit::release() {
  for (auto &[_, t] : texts)
    backend.release(t.image.handle);
  for (auto &[_, i] : images)
    backend.release(i.handle);
  texts.clear();
  images.clear();
  fonts.reset();
}
const Image &Toolkit::image(const std::string &name, bool smoothImage) {
  auto alias = assets.find(name);
  const auto &file = alias == assets.end() ? name : alias->second;
  auto key = std::pair{file, smoothImage};
  if (auto found = images.find(key); found != images.end())
    return found->second;
  check(plainName(file) && imageName(file), "invalid asset: " + file);
  auto surface = loadImage(root / "assets" / file);
  check(surface != nullptr, "failed loading " + file);
  Image out{backend.upload(surface.get(), smoothImage), surface->w, surface->h,
            smoothImage};
  return images.emplace(key, out).first->second;
}
const Image *Toolkit::declared(const std::string &key) {
  return assets.count(key) ? &image(key) : nullptr;
}
void Toolkit::preload(const J &scene) {
  frame(scene);
  for (auto &[key, file] : assets) {
    check(plainName(file) && imageName(file), "invalid asset: " + file);
    image(key);
  }
}
void Toolkit::drawText(float x, float y, const std::string &str, unsigned c,
                       lua_State *l, int options) {
  float scale = backend.scale();
  auto s = style(l, options, scale);
  int valign = 0;
  auto v = word(l, options, "valign", "top");
  if (v == "baseline")
    valign = 3;
  else
    valign = choice(l, v, "top", "middle", "bottom");
  auto key = s.font + '\x1f' + std::to_string(s.size) + '\x1f' +
             std::to_string(s.wrap) + '\x1f' + std::to_string(s.align) +
             '\x1f' + str;
  auto found = texts.find(key);
  if (found == texts.end()) {
    auto surface = font().render(s, str);
    if (!surface)
      return;
    Image image{backend.upload(surface.get(), true), surface->w, surface->h};
    found = texts.emplace(key, Cached{image}).first;
  }
  found->second.used = count;
  auto &image = found->second.image;
  float w = image.w / scale, h = image.h / scale;
  x -= s.align == 1 ? w / 2 : s.align == 2 ? w : 0;
  if (valign == 3)
    y -= font().measure(s, str).ascent / scale;
  else
    y -= valign == 1 ? h / 2 : valign == 2 ? h : 0;
  Quad q;
  // Alinha ao pixel para os glifos não borrarem.
  q.area = {std::round(x * scale) / scale, std::round(y * scale) / scale, w, h};
  q.source = {0, 0, float(image.w), float(image.h)};
  q.tint = rgb(c, float(field(l, options, "alpha", 1)));
  backend.quad(image, q);
}
void Toolkit::measure(lua_State *l, const std::string &str, int options) {
  float scale = backend.scale();
  auto m = font().measure(style(l, options, scale), str);
  lua_pushnumber(l, m.width / scale);
  lua_pushnumber(l, m.height / scale);
}
} // namespace adam::draw
