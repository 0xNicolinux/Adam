#include "script/vm.hpp"

#include <lua.h>
#include <luacode.h>
#include <lualib.h>

#include <charconv>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <expected>
#include <memory>
#include <new>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#include "base/compiled.hpp"
#include "base/error.hpp"

namespace adam {
namespace {

// "arquivo:linha: mensagem", como o Luau escreve, em partes.
Error parseError(std::string_view text) {
  const std::size_t file = text.find(':');
  if (file == std::string_view::npos) return {std::string(text)};
  const std::string_view rest = text.substr(file + 1);
  int line = 0;
  const auto [end, code] = std::from_chars(rest.data(), rest.data() + rest.size(), line);
  const auto digits = static_cast<std::size_t>(end - rest.data());
  if (code != std::errc{} || !rest.substr(digits).starts_with(": ")) return {std::string(text)};
  return {.message = std::string(rest.substr(digits + 2)),
          .file = std::string(text.substr(0, file)),
          .line = line};
}

int unknownName(lua_State* L) { luaL_error(L, "nome desconhecido: %s", lua_tostring(L, 2)); }

int newGlobal(lua_State* L) {
  luaL_error(L,
             "variável global %s: use local, ou um campo do componente state para algo que precisa ser salvo",
             lua_tostring(L, 2));
}

int print(lua_State* L) {
  for (int i = 1; i <= lua_gettop(L); ++i) {
    std::fprintf(stderr, "%s%s", i > 1 ? " " : "", luaL_tolstring(L, i, nullptr));
    lua_pop(L, 1);
  }
  std::fputc('\n', stderr);
  return 0;
}

void openLibraries(lua_State* L) {
  // Fora: os, debug e coroutine. Uma corrotina guardaria estado que o save não vê.
  const luaL_Reg libraries[] = {{"", luaopen_base},
                                {LUA_TABLIBNAME, luaopen_table},
                                {LUA_STRLIBNAME, luaopen_string},
                                {LUA_MATHLIBNAME, luaopen_math},
                                {LUA_UTF8LIBNAME, luaopen_utf8},
                                {LUA_BITLIBNAME, luaopen_bit32},
                                {LUA_BUFFERLIBNAME, luaopen_buffer},
                                {LUA_VECLIBNAME, luaopen_vector}};
  for (const luaL_Reg& library : libraries) {
    lua_pushcfunction(L, library.func, library.name);
    lua_pushstring(L, library.name);
    lua_call(L, 1, 0);
  }
  for (const char* name : {"gcinfo", "getfenv", "setfenv", "newproxy"}) {
    lua_pushnil(L);
    lua_setglobal(L, name);
  }
  lua_getglobal(L, LUA_MATHLIBNAME);
  for (const char* name : {"random", "randomseed"}) {
    lua_pushnil(L);
    lua_setfield(L, -2, name);
  }
  lua_pop(L, 1);
  lua_pushcfunction(L, print, "print");
  lua_setglobal(L, "print");
}

}  // namespace

Vm::Vm(void* owner) : owner_(owner), state_(lua_newstate(allocate, this)) {
  if (state_ == nullptr) throw std::bad_alloc();
  lua_callbacks(state_)->userdata = this;
  lua_callbacks(state_)->interrupt = interrupt;
  openLibraries(state_);
}

Vm::~Vm() { lua_close(state_); }

void* Vm::owner(lua_State* state) { return static_cast<Vm*>(lua_callbacks(state)->userdata)->owner_; }

void* Vm::allocate(void* self, void* block, std::size_t oldSize, std::size_t newSize) {
  auto& vm = *static_cast<Vm*>(self);
  if (newSize == 0) {
    vm.memory_ -= oldSize;
    std::free(block);
    return nullptr;
  }
  if (newSize > oldSize && vm.memory_ + (newSize - oldSize) > maxMemory) return nullptr;
  void* result = std::realloc(block, newSize);
  if (result != nullptr) vm.memory_ = vm.memory_ - oldSize + newSize;
  return result;
}

void Vm::interrupt(lua_State* state, int collecting) {
  if (collecting >= 0) return;
  Vm& vm = *static_cast<Vm*>(lua_callbacks(state)->userdata);
  ++vm.work_;
  // Uma volta que procura em um texto enorme conta como qualquer outra: só o relógio a pega.
  if (vm.work_ % 16 == 0 && std::chrono::steady_clock::now() - vm.began_ > maxTime) vm.work_ = maxWork + 1;
  if (vm.work_ > maxWork) {
    luaL_where(state, 0);  // a linha do laço; luaL_error daria a de quem chamou a função
    lua_pushstring(state, "trabalho demais em um passo só. Há um laço sem fim?");
    lua_concat(state, 2);
    lua_error(state);
  }
}

// Nomes que não existem viram erro na linha em que são usados.
void Vm::watchGlobals() {
  lua_pushvalue(state_, LUA_GLOBALSINDEX);
  lua_setreadonly(state_, -1, 0);
  lua_createtable(state_, 0, 2);
  lua_pushcfunction(state_, unknownName, "unknownName");
  lua_setfield(state_, -2, "__index");
  lua_pushcfunction(state_, newGlobal, "newGlobal");
  lua_setfield(state_, -2, "__newindex");
  lua_setreadonly(state_, -1, 1);
  lua_setmetatable(state_, -2);
  lua_setreadonly(state_, -1, 1);
  lua_pop(state_, 1);
}

std::string toBytecode(std::string_view source) {
  lua_CompileOptions options{};
  options.optimizationLevel = 1;
  options.debugLevel = 1;
  // Sem isto, state.score seria lido uma vez só, ao carregar o arquivo, como se fosse math.pi.
  const char* const mutableGlobals[] = {"state", "entity", nullptr};
  options.mutableGlobals = mutableGlobals;
  std::size_t size = 0;
  const std::unique_ptr<char, decltype(&std::free)> code(
      luau_compile(source.data(), source.size(), &options, &size), &std::free);
  return {code.get(), size};
}

Result<void> Vm::load(const std::string& file, std::string_view source) {
  const std::string code(isCompiled(source) ? codeOf(source) : toBytecode(source));
  // "=" faz o Luau mostrar o nome como está.
  if (luau_load(state_, ("=" + file).c_str(), code.data(), code.size(), 0) != 0) {
    Error error = parseError(lua_tostring(state_, -1));
    lua_pop(state_, 1);
    return std::unexpected(std::move(error));
  }
  return {};
}

Result<void> Vm::run(const std::string& file, std::string_view source, int results) {
  luaL_sandbox(state_);
  if (auto done = load(file, source); !done) return done;
  // Só depois de carregar: o Luau já procura math.floor e afins ali, onde um erro não teria linha.
  watchGlobals();
  return call(0, results);
}

Result<void> Vm::call(int arguments, int results) {
  work_ = 0;
  began_ = std::chrono::steady_clock::now();
  if (lua_pcall(state_, arguments, results, 0) == LUA_OK) return {};
  const char* text = lua_tostring(state_, -1);
  Error error = text != nullptr ? parseError(text) : Error{"o script parou com um erro que não é texto"};
  lua_pop(state_, 1);
  return std::unexpected(std::move(error));
}

}  // namespace adam
