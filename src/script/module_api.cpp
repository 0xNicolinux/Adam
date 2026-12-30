#include <lua.h>
#include <lualib.h>

#include <expected>
#include <format>
#include <string>

#include "base/error.hpp"
#include "script/entity_api.hpp"
#include "script/vm.hpp"

namespace adam {
namespace {

constexpr const char* known = "adam.modules";

// Compila o arquivo e deixa a função que o executa na pilha.
void load(lua_State* L, const std::string& file) {
  const ScriptContext& context = *static_cast<ScriptContext*>(Vm::owner(L));
  const auto source = context.read(file);
  if (!source) luaL_error(L, "%s: %s", file.c_str(), source.error().message.c_str());
  const auto done = context.vm->load(file, *source);
  if (done) return;
  // O erro é do outro arquivo: a linha que vale é a dele, e não a de quem chamou require.
  const Error& error = done.error();
  if (error.file.empty()) luaL_error(L, "%s: %s", file.c_str(), error.message.c_str());
  lua_pushstring(L, std::format("{}:{}: {}", error.file, error.line, error.message).c_str());
  lua_error(L);
}

// require("contas") executa contas.luau uma vez e devolve a tabela dele, que não muda mais: o que muda
// durante a partida fica no mundo, ou não entraria no save.
int require(lua_State* L) {
  const char* const name = luaL_checkstring(L, 1);
  luaL_findtable(L, LUA_REGISTRYINDEX, known, 8);
  lua_getfield(L, 2, name);
  if (lua_istable(L, 3)) return 1;
  if (lua_isboolean(L, 3)) luaL_error(L, "%s e este arquivo pedem um ao outro", name);
  lua_pop(L, 1);
  lua_pushboolean(L, 1);
  lua_setfield(L, 2, name);
  load(L, std::string(name) + ".luau");
  lua_call(L, 0, 1);
  if (!lua_istable(L, 3)) luaL_error(L, "%s.luau precisa terminar com return { ... }", name);
  lua_setreadonly(L, 3, 1);
  lua_pushvalue(L, 3);
  lua_setfield(L, 2, name);
  return 1;
}

}  // namespace

void openModuleApi(lua_State* L) {
  lua_pushcfunction(L, require, "require");
  lua_setglobal(L, "require");
}

}  // namespace adam
