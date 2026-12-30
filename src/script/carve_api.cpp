#include <lua.h>
#include <lualib.h>

#include <cmath>
#include <string>
#include <string_view>

#include "base/error.hpp"
#include "estado/family.hpp"
#include "estado/schema.hpp"
#include "estado/terrain.hpp"
#include "estado/world.hpp"
#include "script/entity_api.hpp"
#include "script/vm.hpp"

namespace adam {
namespace {

ScriptContext& context(lua_State* L) { return *static_cast<ScriptContext*>(Vm::owner(L)); }

EntityId carveAt(lua_State* L) {
  const EntityId id = aliveAt(L, 1);
  const World& world = context(L).world;
  const auto component = world.schema().component("carve");
  if (!component || !world.has(id, *component)) luaL_error(L, "este objeto não tem o componente carve");
  return id;
}

Vec3 pointAt(lua_State* L, int index) {
  const float* v = luaL_checkvector(L, index);
  if (!std::isfinite(v[0]) || !std::isfinite(v[1]) || !std::isfinite(v[2]))
    luaL_error(L, "recebeu um ponto que não existe (nan ou infinito)");
  return {v[0], v[1], v[2]};
}

// carve.set(map, at, "#"): troca o bloco que está neste ponto da cena; "." o tira.
int set(lua_State* L) {
  const EntityId id = carveAt(L);
  const std::string_view letter = luaL_checkstring(L, 3);
  if (letter.size() != 1) luaL_error(L, "carve.set pede uma letra do mapa, ou “.” para tirar o bloco");
  if (const auto done = context(L).carver.set(id, pointAt(L, 2), letter[0]); !done)
    luaL_error(L, "%s", done.error().text().c_str());
  return 0;
}

// carve.get(map, at): a letra do bloco que está neste ponto da cena, ou ".".
int get(lua_State* L) {
  const EntityId id = carveAt(L);
  const auto found = context(L).carver.get(id, pointAt(L, 2));
  if (!found) luaL_error(L, "%s", found.error().text().c_str());
  const char letter = *found;
  lua_pushlstring(L, &letter, 1);
  return 1;
}

// carve.dig(ground, at, radius, depth): afunda o chão em volta deste ponto; depth negativo o levanta.
int dig(lua_State* L) {
  const EntityId id = carveAt(L);
  const auto radius = static_cast<float>(luaL_checknumber(L, 3));
  const auto depth = static_cast<float>(luaL_checknumber(L, 4));
  if (!(radius > 0 && radius <= 1000) || !(std::abs(depth) <= 1000))
    luaL_error(L, "carve.dig pede um raio de até 1000 metros e uma fundura entre -1000 e 1000");
  if (const auto done = context(L).carver.dig(id, pointAt(L, 2), radius, depth); !done)
    luaL_error(L, "%s", done.error().text().c_str());
  return 0;
}

// carve.bore(ground, from, to, radius): abre um túnel de um ponto a outro; onde ele sai do chão, fica a boca.
int bore(lua_State* L) {
  const EntityId id = carveAt(L);
  const auto radius = static_cast<float>(luaL_checknumber(L, 4));
  if (!(radius >= leastBore && radius <= mostBore))
    luaL_error(L, "carve.bore pede um raio de meio metro a 60 metros");
  if (const auto done = context(L).carver.bore(id, pointAt(L, 2), pointAt(L, 3), radius); !done)
    luaL_error(L, "%s", done.error().text().c_str());
  return 0;
}

}  // namespace

void openCarveApi(lua_State* L) {
  const luaL_Reg functions[] = {{"set", set}, {"get", get}, {"dig", dig}, {"bore", bore}};
  lua_createtable(L, 0, 4);
  for (const luaL_Reg& function : functions) {
    lua_pushcfunction(L, function.func, function.name);
    lua_setfield(L, -2, function.name);
  }
  lua_setreadonly(L, -1, 1);
  lua_setglobal(L, "carve");
}

}  // namespace adam
