#include <lua.h>
#include <lualib.h>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

#include "base/error.hpp"
#include "estado/block_map.hpp"
#include "estado/family.hpp"
#include "estado/schema.hpp"
#include "script/entity_api.hpp"
#include "script/tables.hpp"
#include "script/vm.hpp"

namespace adam {
namespace {

ScriptContext& context(lua_State* L) { return *static_cast<ScriptContext*>(Vm::owner(L)); }

// O campo de uma tabela de opções, se houver.
Vec3 vectorOption(lua_State* L, int table, const char* name) {
  Vec3 out;
  lua_rawgetfield(L, table, name);
  if (!lua_isnil(L, -1)) {
    const float* v = luaL_checkvector(L, -1);
    out = {v[0], v[1], v[2]};
  }
  lua_pop(L, 1);
  return out;
}

// scenes.open("house.scene.luau", { at = v, turn = v }): cria a cena e devolve o objeto dela.
int open(lua_State* L) {
  const std::string file = luaL_checkstring(L, 1);
  Vec3 at;
  Vec3 turn;
  if (!lua_isnoneornil(L, 2)) {
    luaL_checktype(L, 2, LUA_TTABLE);
    at = vectorOption(L, 2, "at");
    turn = vectorOption(L, 2, "turn");
  }
  const auto scene = context(L).stage.open(file, at, turn);
  if (!scene) luaL_error(L, "%s", scene.error().text().c_str());
  pushEntity(L, *scene);
  return 1;
}

// scenes.find("door", scene?): a peça com este nome, ou nil.
int find(lua_State* L) {
  const std::string_view called = luaL_checkstring(L, 1);
  const auto scene = lua_isnoneornil(L, 2) ? std::nullopt : std::optional(aliveAt(L, 2));
  const auto piece = findPiece(context(L).world, called, scene);
  if (piece) {
    pushEntity(L, *piece);
  } else {
    lua_pushnil(L);
  }
  return 1;
}

// scenes.marks("cave.map.luau", "o"): os lugares marcados com a letra, a partir do canto do mapa.
int marks(lua_State* L) {
  const std::string file = luaL_checkstring(L, 1);
  const std::string_view letter = luaL_checkstring(L, 2);
  const auto source = context(L).read(file);
  if (!source) luaL_error(L, "%s", source.error().text().c_str());
  const auto map = readBlockMap(file, *source);
  if (!map) luaL_error(L, "%s", map.error().text().c_str());
  if (letter.size() != 1 || !(map->marks.contains(letter) || map->blocks.contains(letter[0])))
    luaL_error(L, "%s não tem a letra “%s” em marks nem em key", file.c_str(), std::string(letter).c_str());
  const auto places = placesOf(*map, letter[0]);
  lua_createtable(L, static_cast<int>(places.size()), 0);
  for (std::size_t i = 0; i < places.size(); ++i) {
    lua_pushvector(L, places[i].x, places[i].y, places[i].z);
    lua_rawseti(L, -2, static_cast<int>(i) + 1);
  }
  return 1;
}

}  // namespace

void openSceneApi(lua_State* L) {
  lua_createtable(L, 0, 3);
  lua_pushcfunction(L, open, "open");
  lua_setfield(L, -2, "open");
  lua_pushcfunction(L, find, "find");
  lua_setfield(L, -2, "find");
  lua_pushcfunction(L, marks, "marks");
  lua_setfield(L, -2, "marks");
  lua_setreadonly(L, -1, 1);
  lua_setglobal(L, "scenes");
}

}  // namespace adam
