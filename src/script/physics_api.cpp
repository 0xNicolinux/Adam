#include <lua.h>
#include <lualib.h>

#include <cmath>
#include <cstddef>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "base/error.hpp"
#include "estado/probe.hpp"
#include "estado/schema.hpp"
#include "script/entity_api.hpp"
#include "script/vm.hpp"

namespace adam {
namespace {

Probe& probe(lua_State* L) {
  ScriptContext& context = *static_cast<ScriptContext*>(Vm::owner(L));
  // Na abertura da partida, o mapa que acabou de nascer já conta, com os pedaços dele.
  if (context.world.frame() == 0) {
    if (const auto done = context.carver.step(); !done) luaL_error(L, "%s", done.error().text().c_str());
  }
  return context.probe;
}

Vec3 pointAt(lua_State* L, int index) {
  const float* v = luaL_checkvector(L, index);
  const Vec3 point{v[0], v[1], v[2]};
  if (!std::isfinite((point.x * point.x) + (point.y * point.y) + (point.z * point.z))) {
    luaL_error(L, "recebeu um ponto que não existe (nan ou infinito)");
  }
  return point;
}

// Uma opção de Choice, com o nome e o valor no topo da pilha. Falso se não for de lá.
bool readChoice(lua_State* L, std::string_view name, Choice& choice) {
  if (name == "skip") {
    choice.skip = aliveAt(L, -1);
  } else if (name == "group") {
    std::size_t size = 0;
    const char* text = luaL_checklstring(L, -1, &size);
    choice.groups = {text, size};
  } else if (name == "ghosts") {
    choice.ghosts = luaL_checkboolean(L, -1) != 0;
  } else {
    return false;
  }
  return true;
}

float measureAt(lua_State* L, int index) {
  const double value = luaL_checknumber(L, index);
  if (!(value > 0 && value <= 1e6)) luaL_error(L, "radius precisa ser maior que zero");
  return static_cast<float>(value);
}

// Passa por cada opção da tabela no índice dado, se houver uma.
template <class Read>
void eachOption(lua_State* L, int index, Read read) {
  if (lua_isnoneornil(L, index)) return;
  luaL_checktype(L, index, LUA_TTABLE);
  for (int at = lua_rawiter(L, index, 0); at >= 0; at = lua_rawiter(L, index, at)) {
    read(lua_type(L, -2) == LUA_TSTRING ? std::string_view(lua_tostring(L, -2)) : std::string_view());
    lua_pop(L, 2);
  }
}

Path pathAt(lua_State* L) {
  Path path{.from = pointAt(L, 1), .to = pointAt(L, 2), .choice = {}};
  eachOption(L, 3, [&](std::string_view name) {
    if (name == "radius") {
      path.radius = measureAt(L, -1);
    } else if (!readChoice(L, name, path.choice)) {
      luaL_error(L, "esta busca aceita radius, skip (objeto), group (texto) e ghosts");
    }
  });
  return path;
}

void pushVector(lua_State* L, Vec3 v) { lua_pushvector(L, v.x, v.y, v.z); }

void pushFinding(lua_State* L, const Finding& finding) {
  lua_createtable(L, 0, 4);
  pushEntity(L, finding.entity);
  lua_setfield(L, -2, "entity");
  pushVector(L, finding.at);
  lua_setfield(L, -2, "at");
  pushVector(L, finding.normal);
  lua_setfield(L, -2, "normal");
  lua_pushnumber(L, finding.distance);
  lua_setfield(L, -2, "distance");
}

// Um erro da física vira erro do script, na linha que perguntou.
template <class T>
const T& checked(lua_State* L, const Result<T>& result) {
  if (!result) luaL_error(L, "%s", result.error().text().c_str());
  return *result;
}

// physics.cast(from, to, options?): { entity, at, normal, distance } do primeiro corpo no caminho, ou nil.
int cast(lua_State* L) {
  const auto found = probe(L).first(pathAt(L));
  if (const std::optional<Finding>& finding = checked(L, found)) {
    pushFinding(L, *finding);
  } else {
    lua_pushnil(L);
  }
  return 1;
}

// physics.castAll(from, to, options?): a lista de todos, do mais perto ao mais longe.
int castAll(lua_State* L) {
  const auto found = probe(L).along(pathAt(L));
  const std::vector<Finding>& list = checked(L, found);
  lua_createtable(L, static_cast<int>(list.size()), 0);
  for (std::size_t i = 0; i < list.size(); ++i) {
    pushFinding(L, list[i]);
    lua_rawseti(L, -2, static_cast<int>(i) + 1);
  }
  return 1;
}

// physics.touching(at, options): os corpos que tocam uma bola, com radius, ou uma caixa, com size e turn.
int touching(lua_State* L) {
  Zone zone{.at = pointAt(L, 1), .size = {}, .turn = {}, .choice = {}};
  eachOption(L, 2, [&](std::string_view name) {
    if (name == "radius") {
      zone.radius = measureAt(L, -1);
    } else if (name == "size") {
      zone.size = pointAt(L, -1);
    } else if (name == "turn") {
      zone.turn = pointAt(L, -1);
    } else if (!readChoice(L, name, zone.choice)) {
      luaL_error(L, "esta busca aceita radius ou size, turn, skip (objeto), group (texto) e ghosts");
    }
  });
  const bool box = zone.size.x > 0 && zone.size.y > 0 && zone.size.z > 0;
  if (box == (zone.radius > 0)) {
    luaL_error(L, "physics.touching pede radius, de uma bola, ou size, de uma caixa: um dos dois");
  }
  const auto found = probe(L).inside(zone);
  const std::vector<EntityId>& list = checked(L, found);
  lua_createtable(L, static_cast<int>(list.size()), 0);
  for (std::size_t i = 0; i < list.size(); ++i) {
    pushEntity(L, list[i]);
    lua_rawseti(L, -2, static_cast<int>(i) + 1);
  }
  return 1;
}

// physics.way(from, to, options?): os pontos de um caminho em volta do que não se move, e se ele chega lá.
int way(lua_State* L) {
  Errand errand{.from = pointAt(L, 1), .to = pointAt(L, 2), .ignores = {}};
  eachOption(L, 3, [&](std::string_view name) {
    if (name == "flat" || name == "floats") {
      (name == "flat" ? errand.flat : errand.floats) = luaL_checkboolean(L, -1) != 0;
      return;
    }
    if (name == "ignores") {
      errand.ignores = luaL_checkstring(L, -1);
      return;
    }
    for (const auto& [option, target] : {std::pair{"radius", &errand.radius},
                                         {"height", &errand.height},
                                         {"stepUp", &errand.stepUp},
                                         {"maxSlope", &errand.slope},
                                         {"jump", &errand.jump},
                                         {"drop", &errand.drop},
                                         {"pace", &errand.pace}}) {
      if (name != option) continue;
      const double value = luaL_checknumber(L, -1);
      if (!(value >= 0 && value <= 1000)) luaL_error(L, "%s vai de 0 a 1000", option);
      *target = static_cast<float>(value);
      return;
    }
    luaL_error(
        L, "physics.way aceita radius, height, stepUp, maxSlope, jump, drop, pace, flat, floats e ignores");
  });
  if (errand.radius < 0.05F || errand.radius > 20) luaL_error(L, "radius vai de 0,05 a 20 metros");
  const auto found = probe(L).way(errand);
  const Route& way = checked(L, found);
  lua_createtable(L, static_cast<int>(way.stops.size()), 0);
  for (std::size_t i = 0; i < way.stops.size(); ++i) {
    pushVector(L, way.stops[i].at);
    lua_rawseti(L, -2, static_cast<int>(i) + 1);
  }
  lua_pushboolean(L, way.whole ? 1 : 0);
  return 2;
}

}  // namespace

void openPhysicsApi(lua_State* L) {
  const luaL_Reg functions[] = {{"cast", cast}, {"castAll", castAll}, {"touching", touching}, {"way", way}};
  lua_createtable(L, 0, 4);
  for (const luaL_Reg& function : functions) {
    lua_pushcfunction(L, function.func, function.name);
    lua_setfield(L, -2, function.name);
  }
  lua_setreadonly(L, -1, 1);
  lua_setglobal(L, "physics");
}

}  // namespace adam
