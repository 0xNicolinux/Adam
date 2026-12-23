#pragma once
#include "json.hpp"
#include <memory>
// O Lua é compilado como C++ (src/CMakeLists.txt), então não há extern "C" aqui.
#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>

namespace adam {
// Uma VM Lua fechada: sem arquivos, processos, relógio ou sorteio. O que as regras
// (game.lua) e o desenho (draw.lua) enxergam é adam.*, math, string e table.
class Script {
  std::unique_ptr<lua_State, void (*)(lua_State *)> vm;
  fs::path folder;
  int budget;

public:
  // budget é o limite de instruções por chamada.
  Script(fs::path folder, int budget);
  operator lua_State *() const { return vm.get(); }
  // Executa um arquivo da pasta do jogo.
  void run(const std::string &file);
  // Chama a função global com os argumentos já descritos em JSON.
  // A falha vira std::runtime_error com arquivo e linha do jogo.
  void call(const char *function, std::initializer_list<const J *> args, int results);
};

void push(lua_State *l, const J &value);
// Lê o valor do topo da pilha. Recusa o que um save não guardaria.
J read(lua_State *l, const std::string &name = "s");

// Transforma exceções de C++ em erros de Lua com a mesma mensagem.
template <lua_CFunction f> int guard(lua_State *l) {
  try {
    return f(l);
  } catch (const std::exception &e) {
    lua_pushstring(l, e.what());
  }
  return lua_error(l);
}
} // namespace adam
