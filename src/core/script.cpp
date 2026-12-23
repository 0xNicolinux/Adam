#include "script.hpp"
#include "api.hpp"
#include "physics.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace adam {
namespace {
// Teto somado das VMs: um jogo descuidado falha em vez de esgotar a máquina.
constexpr long long memoryLimit = 512LL * 1024 * 1024;
long long memoryUsed = 0;

void *allocate(void *, void *old, size_t before, size_t after) {
  const long long had = old ? (long long)before : 0;
  if (!after) {
    std::free(old);
    memoryUsed -= had;
    return nullptr;
  }
  const long long grow = (long long)after - had;
  if (grow > 0 && memoryUsed + grow > memoryLimit)
    return nullptr;
  void *next = std::realloc(old, after);
  if (next)
    memoryUsed += grow;
  return next;
}

// Acrescenta a linha do jogo quando o erro nasceu dentro de adam.* ou do C++.
int locate(lua_State *l) {
  const char *text = lua_tostring(l, 1);
  std::string message = text ? text : "erro sem mensagem";
  lua_Debug info;
  for (int level = 1; lua_getstack(l, level, &info); ++level) {
    lua_getinfo(l, "Sl", &info);
    if (info.source[0] != '@' || info.currentline <= 0)
      continue;
    const auto at =
        std::string(info.short_src) + ":" + std::to_string(info.currentline) + ":";
    if (message.find(at) == std::string::npos)
      message += "\n  em " + at;
    break;
  }
  lua_pushlstring(l, message.data(), message.size());
  return 1;
}

int print(lua_State *l) {
  // A saída padrão pertence ao protocolo JSONL.
  for (int i = 1, n = lua_gettop(l); i <= n; ++i) {
    std::fprintf(stderr, "%s%s", i > 1 ? "\t" : "", luaL_tolstring(l, i, nullptr));
    lua_pop(l, 1);
  }
  std::fputc('\n', stderr);
  return 0;
}

void take(lua_State *l, int status) {
  if (status == LUA_OK)
    return;
  const char *text = lua_tostring(l, -1);
  const std::string message = text ? text : "erro desconhecido no Lua";
  lua_pop(l, 1);
  fail(message);
}
// Chama a função que está abaixo dos argumentos.
void invoke(lua_State *l, int args, int results) {
  const int handler = lua_gettop(l) - args;
  lua_pushcfunction(l, locate);
  lua_insert(l, handler);
  const int status = lua_pcall(l, args, results, handler);
  lua_remove(l, handler);
  take(l, status);
}
void compile(lua_State *l, std::string code, const std::string &name) {
  if (code.starts_with("\xEF\xBB\xBF"))
    code.erase(0, 3);
  // "t": bytecode poderia corromper a VM.
  take(l, luaL_loadbufferx(l, code.data(), code.size(), name.c_str(), "t"));
}
// O Lua corta nomes longos; pasta/arquivo basta para achar o jogo.
std::string chunkName(const fs::path &file) {
  return "@" + textOf(file.parent_path().filename() / file.filename());
}

// require("nome"): só módulos .lua ao lado de game.lua, cada um executado uma vez.
int require(lua_State *l) {
  const std::string name = luaL_checkstring(l, 1);
  const auto folder = pathOf(lua_tostring(l, lua_upvalueindex(1)));
  check(!name.empty() && name.size() <= 80 &&
            name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUV"
                                   "WXYZ0123456789_") == std::string::npos,
        "require: use só o nome do módulo, sem pasta nem extensão: " + name);
  lua_pushvalue(l, lua_upvalueindex(2)); // cache
  const int cache = lua_gettop(l);
  if (lua_getfield(l, cache, name.c_str()) != LUA_TNIL) {
    check(!lua_islightuserdata(l, -1), "require em círculo: " + name);
    return 1;
  }
  const auto file = folder / pathOf(name + ".lua");
  check(fs::is_regular_file(fs::symlink_status(file)),
        "módulo não encontrado: " + name + ".lua");
  lua_pushlightuserdata(l, l);
  lua_setfield(l, cache, name.c_str());
  compile(l, readFile(file), chunkName(file));
  lua_call(l, 0, 1);
  if (lua_isnil(l, -1)) {
    lua_pop(l, 1);
    lua_pushboolean(l, true);
  }
  lua_pushvalue(l, -1);
  lua_setfield(l, cache, name.c_str());
  return 1;
}

// adam.data("nome"): assets/nome.json como tabela, lida uma vez. Para folhas, mapas e textos
// que não mudam; o estado do jogo continua só em s.
int data(lua_State *l) {
  const std::string name = luaL_checkstring(l, 1);
  check(!name.empty() && name.size() <= 200 && name.find_first_of("/\\:") == std::string::npos,
        "adam.data: use só o nome do arquivo, sem pasta: " + name);
  lua_pushvalue(l, lua_upvalueindex(2)); // cache
  const int cache = lua_gettop(l);
  if (lua_getfield(l, cache, name.c_str()) != LUA_TNIL)
    return 1;
  const bool whole = name.ends_with(".json") || name.ends_with(".ldtk");
  const auto file = pathOf(lua_tostring(l, lua_upvalueindex(1))) / "assets" /
                    pathOf(whole ? name : name + ".json");
  check(fs::is_regular_file(fs::symlink_status(file)),
        "dados não encontrados em assets/: " + textOf(file.filename()));
  push(l, readJson(file));
  lua_pushvalue(l, -1);
  lua_setfield(l, cache, name.c_str());
  return 1;
}
} // namespace

Script::Script(fs::path where, int budget)
    : vm(luaL_newstate(), lua_close), folder(std::move(where)), budget(budget) {
  auto *l = vm.get();
  check(l, "não foi possível iniciar o Lua");
  // Conta a partir daqui; o que a VM já alocou entra pelo tamanho antigo.
  memoryUsed += lua_gc(l, LUA_GCCOUNT) * 1024LL;
  lua_setallocf(l, allocate, nullptr);
  const luaL_Reg libraries[] = {{"_G", luaopen_base},
                                {"math", luaopen_math},
                                {"table", luaopen_table},
                                {"string", luaopen_string},
                                {"utf8", luaopen_utf8}};
  for (const auto &library : libraries) {
    luaL_requiref(l, library.name, library.func, 1);
    lua_pop(l, 1);
  }
  // pcall sai porque engoliria o limite de instruções; os demais dão acesso a
  // arquivos, a código novo ou ao coletor de lixo.
  for (const char *name : {"dofile", "loadfile", "load", "collectgarbage", "pcall",
                           "xpcall", "warn"}) {
    lua_pushnil(l);
    lua_setglobal(l, name);
  }
  lua_getglobal(l, "math");
  for (const char *name : {"random", "randomseed"}) {
    lua_pushnil(l);
    lua_setfield(l, -2, name);
  }
  lua_pop(l, 1);
  lua_pushcfunction(l, print);
  lua_setglobal(l, "print");
  for (const auto &part : apiParts) {
    compile(l, part.code, std::string("=") + part.name);
    invoke(l, 0, 0);
  }
  lua_getglobal(l, "adam");
  lua_pushcfunction(l, guard<physics>);
  lua_setfield(l, -2, "physics");
  lua_pushstring(l, textOf(folder).c_str());
  lua_newtable(l);
  lua_pushcclosure(l, guard<data>, 2);
  lua_setfield(l, -2, "data");
  lua_pop(l, 1);
  lua_pushstring(l, textOf(folder).c_str());
  lua_newtable(l);
  lua_pushcclosure(l, guard<require>, 2);
  lua_setglobal(l, "require");
}
static void limit(lua_State *l, int budget) {
  lua_sethook(
      l,
      [](lua_State *L, lua_Debug *) {
        luaL_error(L, "limite de instruções: laço sem fim ou passo pesado demais");
      },
      LUA_MASKCOUNT, budget);
}
void Script::run(const std::string &name) {
  const auto file = folder / pathOf(name);
  limit(*this, budget);
  compile(*this, readFile(file), chunkName(file));
  invoke(*this, 0, 0);
}
void Script::call(const char *function, std::initializer_list<const J *> args,
                  int results) {
  auto *l = vm.get();
  limit(l, budget); // rearma a contagem
  lua_getglobal(l, function);
  if (!lua_isfunction(l, -1)) {
    lua_pop(l, 1);
    fail(std::string("falta definir function ") + function);
  }
  for (const J *value : args)
    push(l, *value);
  invoke(l, int(args.size()), results);
}

namespace {
constexpr int nestingLimit = 24;
constexpr int valueLimit = 200000;
constexpr size_t textLimit = 4 * 1024 * 1024;

void pushValue(lua_State *l, const J &v, int depth) {
  check(depth < nestingLimit, "JSON aninhado demais (mais de 24 níveis)");
  luaL_checkstack(l, 4, "JSON grande demais");
  switch (v.type()) {
  case J::value_t::object:
    lua_createtable(l, 0, int(v.size()));
    for (const auto &[key, item] : v.items()) {
      pushValue(l, item, depth + 1);
      lua_setfield(l, -2, key.c_str());
    }
    break;
  case J::value_t::array: {
    lua_createtable(l, int(v.size()), 0);
    int n = 0;
    for (const auto &item : v) {
      pushValue(l, item, depth + 1);
      lua_rawseti(l, -2, ++n);
    }
    break;
  }
  case J::value_t::string: {
    const auto &text = v.get_ref<const std::string &>();
    lua_pushlstring(l, text.data(), text.size());
    break;
  }
  case J::value_t::boolean:
    lua_pushboolean(l, v.get<bool>());
    break;
  case J::value_t::number_integer:
  case J::value_t::number_unsigned:
    lua_pushinteger(l, v.get<lua_Integer>());
    break;
  case J::value_t::number_float:
    lua_pushnumber(l, v.get<double>());
    break;
  default:
    lua_pushnil(l);
  }
}

struct Reader {
  lua_State *l;
  std::string path;
  int values = 0;
  size_t text = 0;

  [[noreturn]] void bad(const std::string &why) {
    fail("estado inválido em " + path + ": " + why);
  }
  J value(int depth) {
    if (++values > valueLimit)
      bad("mais de 200 mil valores; o estado cresce sem parar?");
    switch (lua_type(l, -1)) {
    case LUA_TNUMBER: {
      if (lua_isinteger(l, -1))
        return lua_tointeger(l, -1);
      const double x = lua_tonumber(l, -1);
      if (!std::isfinite(x))
        bad("número infinito ou NaN (divisão por zero?)");
      return x;
    }
    case LUA_TSTRING: {
      size_t size = 0;
      const char *data = lua_tolstring(l, -1, &size);
      if ((text += size) > textLimit)
        bad("mais de 4 MB de texto no estado");
      return std::string(data, size);
    }
    case LUA_TBOOLEAN:
      return bool(lua_toboolean(l, -1));
    case LUA_TTABLE:
      return table(depth);
    default:
      bad(std::string("tipo ") + luaL_typename(l, -1) +
          " não pode ser salvo (só número, texto, booleano e tabela)");
    }
  }
  J table(int depth) {
    if (depth >= nestingLimit)
      bad("tabela aninhada demais (referência circular?)");
    luaL_checkstack(l, 4, "estado grande demais");
    const auto n = lua_Integer(lua_rawlen(l, -1));
    // Tabela vazia vira {}: o JSON não tem como saber que seria uma lista.
    J out = n ? J::array() : J::object();
    if (n) {
      if (n > valueLimit)
        bad("mais de 200 mil valores; o estado cresce sem parar?");
      out.get_ref<J::array_t &>().resize(size_t(n));
    }
    lua_pushnil(l);
    while (lua_next(l, -2)) {
      const auto parent = path.size();
      if (n) {
        const auto k = lua_isinteger(l, -2) ? lua_tointeger(l, -2) : 0;
        if (k < 1 || k > n)
          bad("a tabela mistura lista com chaves nomeadas, ou tem buracos");
        path += "[" + std::to_string(k) + "]";
        out[size_t(k - 1)] = value(depth + 1);
      } else {
        if (lua_type(l, -2) != LUA_TSTRING)
          bad("chave que não é texto; use uma lista a partir de 1 ou chaves de texto");
        const std::string key = lua_tostring(l, -2);
        path += "." + key;
        out[key] = value(depth + 1);
      }
      path.resize(parent);
      lua_pop(l, 1);
    }
    return out;
  }
};
} // namespace
void push(lua_State *l, const J &value) { pushValue(l, value, 0); }
J read(lua_State *l, const std::string &name) { return Reader{l, name}.value(0); }
} // namespace adam
