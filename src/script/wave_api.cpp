#include <lua.h>
#include <lualib.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

#include "estado/schema.hpp"
#include "estado/waters.hpp"
#include "estado/wave.hpp"
#include "estado/world.hpp"
#include "script/entity_api.hpp"
#include "script/vm.hpp"

namespace adam {
namespace {

float length2(Vec3 v) { return (v.x * v.x) + (v.y * v.y) + (v.z * v.z); }

// A onda do objeto passado em primeiro lugar, no mar dela.
struct Chosen {
  std::vector<Wave> sea;
  std::size_t index = 0;
  [[nodiscard]] const Wave& wave() const { return sea[index]; }
};
Chosen waveAt(lua_State* L) {
  const ScriptContext& context = *static_cast<ScriptContext*>(Vm::owner(L));
  const EntityId id = aliveAt(L, 1);
  const auto component = context.world.schema().component("wave");
  if (!component || !context.world.has(id, *component)) luaL_error(L, "este objeto não tem wave");
  if (context.wave == nullptr) luaL_error(L, "falta wave.luau, com a forma da onda, na pasta do jogo");
  auto sea = readSea(context.world, *context.wave);
  if (!sea) luaL_error(L, "%s", sea.error().text().c_str());
  const auto mine = std::ranges::find(*sea, id, &Wave::id);
  if (mine == sea->end()) luaL_error(L, "este objeto não tem wave");
  const auto index = static_cast<std::size_t>(mine - sea->begin());
  return {.sea = *std::move(sea), .index = index};
}

double numberAt(lua_State* L, int index) {
  const double value = luaL_checknumber(L, index);
  if (!std::isfinite(value)) luaL_error(L, "recebeu um número que não existe (nan ou infinito)");
  return value;
}

Vec3 pointAt(lua_State* L, int index) {
  const float* v = luaL_checkvector(L, index);
  const Vec3 point{v[0], v[1], v[2]};
  if (!std::isfinite(length2(point))) luaL_error(L, "recebeu um ponto que não existe (nan ou infinito)");
  return point;
}

// waves.at(wave, u, x): o ponto da água, a direção para fora dela, a espuma e o lugar na água (skin). x é o
// lugar ao longo da crista; com o mar sem giro, é o x da cena.
int at(lua_State* L) {
  const Chosen chosen = waveAt(L);
  const double x = numberAt(L, 3);
  const WavePoint point = wavePoint(chosen.wave(), numberAt(L, 2), x);
  lua_pushvector(L, point.at.x, point.at.y, point.at.z);
  lua_pushvector(L, point.normal.x, point.normal.y, point.normal.z);
  lua_pushnumber(L, point.foam);
  lua_pushnumber(L, point.skin + skinShift(chosen.sea, chosen.index, x));
  return 4;
}

// waves.near(wave, point, u?): o u do ponto da água mais perto, só em volta do u dado, se houver,
// e o x dele ao longo da crista.
int near(lua_State* L) {
  const std::optional<double> hint = lua_isnoneornil(L, 3) ? std::nullopt : std::optional(numberAt(L, 3));
  const Chosen chosen = waveAt(L);
  const Vec3 point = pointAt(L, 2);
  lua_pushnumber(L, waveNear(chosen.wave(), point, hint));
  lua_pushnumber(L, chosen.wave().toSea(point).x);
  return 2;
}

// waves.over(wave, point): quantos metros até a água acima, ou nil a céu aberto.
int over(lua_State* L) {
  const std::optional<double> room = waveOver(waveAt(L).wave(), pointAt(L, 2));
  if (room) {
    lua_pushnumber(L, *room);
  } else {
    lua_pushnil(L);
  }
  return 1;
}

// waves.depth(point): quantos metros abaixo da água o ponto está, negativo se estiver acima, e para onde a
// água dali olha e anda. Vale para pool e para o mar; nil onde não há água.
int depth(lua_State* L) {
  const ScriptContext& context = *static_cast<ScriptContext*>(Vm::owner(L));
  const Vec3 point = pointAt(L, 1);
  const auto waters = Waters::read(context.world, context.wave);
  if (!waters) luaL_error(L, "%s", waters.error().text().c_str());
  const auto water = waters->at(point);
  if (!water) {
    lua_pushnil(L);
    return 1;
  }
  lua_pushnumber(L, water->depth);
  lua_pushvector(L, water->normal.x, water->normal.y, water->normal.z);
  lua_pushvector(L, water->speed.x, water->speed.y, water->speed.z);
  return 3;
}

}  // namespace

void openWaveApi(lua_State* L) {
  const luaL_Reg functions[] = {{"at", at}, {"near", near}, {"over", over}, {"depth", depth}};
  lua_createtable(L, 0, 4);
  for (const luaL_Reg& function : functions) {
    lua_pushcfunction(L, function.func, function.name);
    lua_setfield(L, -2, function.name);
  }
  lua_setreadonly(L, -1, 1);
  lua_setglobal(L, "waves");
}

}  // namespace adam
