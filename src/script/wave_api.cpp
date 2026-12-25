#include <lua.h>
#include <lualib.h>

#include <cmath>
#include <optional>

#include "estado/schema.hpp"
#include "estado/wave.hpp"
#include "estado/world.hpp"
#include "script/entity_api.hpp"
#include "script/vm.hpp"

namespace adam {
namespace {

float length2(Vec3 v) { return (v.x * v.x) + (v.y * v.y) + (v.z * v.z); }

// A onda do objeto passado em primeiro lugar.
Wave waveAt(lua_State* L) {
  const ScriptContext& context = *static_cast<ScriptContext*>(Vm::owner(L));
  const EntityId id = aliveAt(L, 1);
  const auto component = context.world.schema().component("wave");
  if (!component || !context.world.has(id, *component)) luaL_error(L, "este objeto não tem wave");
  if (context.wave == nullptr) luaL_error(L, "falta wave.luau, com a forma da onda, na pasta do jogo");
  const Wave wave = readWave(context.world, *context.wave, id);
  if (!std::isfinite(wave.age) || !std::isfinite(wave.peel) || !std::isfinite(length2(wave.at))) {
    luaL_error(L, "at, waveAge e peel da onda precisam ser números de verdade");
  }
  return wave;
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

// waves.at(wave, u, x): o ponto da água, a direção para fora dela, a espuma e o lugar na água (skin).
int at(lua_State* L) {
  const WavePoint point = wavePoint(waveAt(L), numberAt(L, 2), numberAt(L, 3));
  lua_pushvector(L, point.at.x, point.at.y, point.at.z);
  lua_pushvector(L, point.normal.x, point.normal.y, point.normal.z);
  lua_pushnumber(L, point.foam);
  lua_pushnumber(L, point.skin);
  return 4;
}

// waves.near(wave, point, u?): o u do ponto da água mais perto, só em volta do u dado, se houver.
int near(lua_State* L) {
  const std::optional<double> hint = lua_isnoneornil(L, 3) ? std::nullopt : std::optional(numberAt(L, 3));
  lua_pushnumber(L, waveNear(waveAt(L), pointAt(L, 2), hint));
  return 1;
}

// waves.over(wave, point): quantos metros até a água acima, ou nil a céu aberto.
int over(lua_State* L) {
  const std::optional<double> room = waveOver(waveAt(L), pointAt(L, 2));
  if (room) {
    lua_pushnumber(L, *room);
  } else {
    lua_pushnil(L);
  }
  return 1;
}

}  // namespace

void openWaveApi(lua_State* L) {
  const luaL_Reg functions[] = {{"at", at}, {"near", near}, {"over", over}};
  lua_createtable(L, 0, 3);
  for (const luaL_Reg& function : functions) {
    lua_pushcfunction(L, function.func, function.name);
    lua_setfield(L, -2, function.name);
  }
  lua_setreadonly(L, -1, 1);
  lua_setglobal(L, "waves");
}

}  // namespace adam
