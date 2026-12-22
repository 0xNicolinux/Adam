#pragma once
#include "json.hpp"
#include <memory>
extern "C" {
#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
}

// Máquinas Lua das regras (game.lua) e da apresentação (draw.lua).
namespace adam {
using LuaPtr = std::unique_ptr<lua_State, void (*)(lua_State *)>;

LuaPtr newLua();
// Base sem acesso a arquivos, carga de código ou captura do limite de instruções.
void openSandbox(lua_State *);
// Carrega a biblioteca adam.* (src/core/api).
void loadApi(lua_State *);
// Executa um arquivo de texto. Bytecode é recusado.
void runFile(lua_State *, const std::string &path, const char *fallback);
// lua_pcall que converte a falha em exceção.
void call(lua_State *, int args, int results, const char *fallback);
// Rearma o limite de instruções. A mensagem vira o erro Lua.
void limitInstructions(lua_State *, lua_Hook hook, int count);

void push(lua_State *, const J &);
// Lê o valor do topo da pilha como JSON.
J read(lua_State *, int depth = 0);
} // namespace adam
