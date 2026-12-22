#include "assets/names.hpp"
#include "commands.hpp"
#include <algorithm>
#include <cmath>

namespace adam::three::gfx {
namespace {
template <class T> T &self(lua_State *l, int n) {
  return *static_cast<T *>(lua_touserdata(l, lua_upvalueindex(n)));
}
} // namespace

float num(lua_State *l, int i) {
  double x = luaL_checknumber(l, i);
  if (!std::isfinite(x) || std::abs(x) > 1e7)
    luaL_error(l, "invalid coordinate");
  return float(x);
}
V vec(lua_State *l, int i) { return {num(l, i), num(l, i + 1), num(l, i + 2)}; }
unsigned rgb(lua_State *l, int i) { return unsigned(luaL_checkinteger(l, i)); }
void tint(unsigned c, float k) {
  glColor3f(std::min(1.f, ((c >> 16) & 255) * k / 255),
            std::min(1.f, ((c >> 8) & 255) * k / 255),
            std::min(1.f, (c & 255) * k / 255));
}
Display &screen(lua_State *l) { return self<Display>(l, 1); }
Canvas3D::Assets &store(lua_State *l) { return self<Canvas3D::Assets>(l, 2); }
std::string plain(lua_State *l, int i, const char *extension) {
  std::string name = luaL_checkstring(l, i);
  if (!plainName(name))
    luaL_error(l, "asset names have no folders: %s", name.c_str());
  return name.ends_with(extension) ? name : name + extension;
}
const V sun = defaultSun();
void shade(lua_State *l, unsigned color, V normal, float legacy) {
  if (store(l).lighting.active) {
    glNormal3fv(&normal.x);
    tint(color);
  } else
    tint(color, legacy);
}
} // namespace adam::three::gfx
