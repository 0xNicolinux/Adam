#include "lua.hpp"
#include "api.hpp"
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <utility>

namespace adam {
namespace {
// Teto somado de todas as VMs: um jogo descuidado falha com "not enough memory"
// em vez de esgotar a máquina.
constexpr long long memoryLimit = 512LL * 1024 * 1024;
std::atomic<long long> memoryUsed{0};
void *capped(void *, void *ptr, size_t before, size_t after) {
  const long long old = ptr ? static_cast<long long>(before) : 0;
  if (!after) {
    std::free(ptr);
    memoryUsed -= old;
    return nullptr;
  }
  const long long grow = static_cast<long long>(after) - old;
  if (grow > 0 && memoryUsed + grow > memoryLimit)
    return nullptr;
  void *next = std::realloc(ptr, after);
  if (next)
    memoryUsed += grow;
  return next;
}
// Junta à mensagem a linha do projeto que levou ao erro, quando ele nasceu
// dentro de adam.* ou de uma função em C.
int locate(lua_State *l) {
  const char *text = lua_tostring(l, 1);
  std::string message = text ? text : "erro sem mensagem";
  lua_Debug info;
  for (int level = 1; lua_getstack(l, level, &info); ++level) {
    lua_getinfo(l, "Sl", &info);
    if (info.source[0] != '@' || info.currentline <= 0)
      continue;
    const auto at = std::string(info.short_src) + ":" +
                    std::to_string(info.currentline) + ":";
    if (message.find(at) == std::string::npos)
      message += "\n  em " + at;
    break;
  }
  lua_pushstring(l, message.c_str());
  return 1;
}
} // namespace
LuaPtr newLua() {
  LuaPtr vm(luaL_newstate(), lua_close);
  check(vm != nullptr, "Lua init");
  lua_setallocf(vm.get(), capped, nullptr);
  return vm;
}
static int printToStderr(lua_State *l) {
  // A saída padrão pertence ao protocolo JSONL.
  for (int i = 1; i <= lua_gettop(l); ++i) {
    fprintf(stderr, "%s%s", i > 1 ? "\t" : "", luaL_tolstring(l, i, nullptr));
    lua_pop(l, 1);
  }
  fputc('\n', stderr);
  return 0;
}
void openSandbox(lua_State *l) {
  luaL_requiref(l, "_G", luaopen_base, 1);
  lua_pop(l, 1);
  for (auto name : {"dofile", "loadfile", "load", "require", "collectgarbage",
                    "pcall", "xpcall", "getmetatable", "setmetatable", "rawset",
                    "rawget", "rawequal", "rawlen", "warn"}) {
    lua_pushnil(l);
    lua_setglobal(l, name);
  }
  lua_pushcfunction(l, printToStderr);
  lua_setglobal(l, "print");
  for (auto [name, open] :
       {std::pair{"math", luaopen_math}, std::pair{"table", luaopen_table},
        std::pair{"string", luaopen_string}}) {
    luaL_requiref(l, name, open, 1);
    lua_pop(l, 1);
  }
}
static void require(lua_State *l, int status, const char *fallback) {
  if (!status)
    return;
  std::string message = lua_isstring(l, -1) ? lua_tostring(l, -1) : fallback;
  lua_pop(l, 1);
  throw std::runtime_error(message);
}
void loadApi(lua_State *l) {
  require(l,
          luaL_loadbuffer(l, api, std::strlen(api), "=adam") ||
              lua_pcall(l, 0, 0, 0),
          "Lua API error");
}
void runFile(lua_State *l, const std::string &path, const char *fallback) {
  // Resolve somente arquivos irmãos. A VM restrita nunca recebe package.
  lua_pushstring(l, std::filesystem::path(path).parent_path().string().c_str());
  lua_pushcclosure(
      l,
      [](lua_State *L) -> int {
        size_t size;
        const char *key = luaL_checklstring(L, 1, &size);
        if (!size || size > 80 ||
            std::strspn(key, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVW"
                             "XYZ0123456789_") != size)
          return luaL_error(L, "invalid local module");
        int status = 0;
        {
          namespace fs = std::filesystem;
          auto file = fs::path(lua_tostring(L, lua_upvalueindex(1))) /
                      (std::string(key) + ".lua");
          std::error_code ec;
          if (!fs::is_regular_file(fs::symlink_status(file, ec)))
            return 0;
          if (fs::file_size(file, ec) > 1024 * 1024 || ec)
            status = -1;
          else {
            std::ifstream stream(file, std::ios::binary);
            std::string code{std::istreambuf_iterator<char>(stream), {}};
            status = stream.fail()
                         ? -1
                         : luaL_loadbufferx(
                               L, code.data(), code.size(),
                               ("@" + file.filename().string()).c_str(), "t");
          }
        }
        if (status < 0)
          return luaL_error(L, "cannot read module");
        if (status)
          return lua_error(L);
        return 1;
      },
      1);
  require(l, luaL_loadstring(l, R"lua(
    local find, fallback = ..., require
    local cache, loading = {}, {}
    function require(name)
      if cache[name] ~= nil then return cache[name] end
      if loading[name] then error("circular module: "..name) end
      if fallback and (type(name)~="string" or not name:match("^[%w_]+$")) then return fallback(name) end
      local chunk=find(name)
      if not chunk then
        if fallback then return fallback(name) end
        error("missing local module: "..name)
      end
      loading[name]=true
      local value=chunk(name)
      loading[name]=nil
      if value==nil then value=true end
      cache[name]=value
      return value
    end
  )lua"),
          fallback);
  lua_insert(l, -2);
  call(l, 1, 0, fallback);
  std::ifstream in(path, std::ios::binary);
  if (!in)
    throw std::runtime_error("não foi possível abrir " + path);
  std::string code{std::istreambuf_iterator<char>(in), {}};
  if (code.starts_with("\xEF\xBB\xBF"))
    code.erase(0, 3);
  // Só pasta/arquivo: o Lua corta nomes longos e esconderia o projeto.
  const std::filesystem::path full(path);
  const auto name =
      "@" + (full.parent_path().filename() / full.filename()).generic_string();
  require(l, luaL_loadbufferx(l, code.data(), code.size(), name.c_str(), "t"),
          fallback);
  call(l, 0, 0, fallback);
}
void call(lua_State *l, int args, int results, const char *fallback) {
  const int handler = lua_gettop(l) - args;
  if (!lua_isfunction(l, handler))
    throw std::runtime_error(std::string(fallback) +
                             ": a função chamada não está definida");
  lua_pushcfunction(l, locate);
  lua_insert(l, handler);
  const int status = lua_pcall(l, args, results, handler);
  lua_remove(l, handler);
  require(l, status, fallback);
}
void limitInstructions(lua_State *l, lua_Hook hook, int count) {
  lua_sethook(l, hook, LUA_MASKCOUNT, count);
}
namespace {
constexpr int nestingLimit = 24;
constexpr int valueLimit = 200000;
constexpr size_t textLimit = 4 * 1024 * 1024;

void pushValue(lua_State *l, const J &v, int depth) {
  check(depth < nestingLimit, "JSON aninhado demais (mais de 24 níveis)");
  check(lua_checkstack(l, 4), "JSON grande demais para o Lua");
  if (v.isObject() || v.isArray()) {
    lua_newtable(l);
    for (auto it = v.begin(); it != v.end(); ++it) {
      pushValue(l, *it, depth + 1);
      if (v.isArray())
        lua_rawseti(l, -2, it.index() + 1);
      else
        lua_setfield(l, -2, it.name().c_str());
    }
  } else if (v.isBool())
    lua_pushboolean(l, v.asBool());
  else if (v.type() == Json::intValue || v.type() == Json::uintValue)
    lua_pushinteger(l, v.asInt64());
  else if (v.isNumeric())
    lua_pushnumber(l, v.asDouble());
  else if (v.isString())
    lua_pushstring(l, v.asCString());
  else
    lua_pushnil(l);
}

struct Reader {
  lua_State *l;
  std::string path = "s";
  int values = 0;
  size_t text = 0;

  [[noreturn]] void fail(const std::string &why) {
    throw std::runtime_error("estado inválido em " + path + ": " + why);
  }
  J value(int depth) {
    if (++values > valueLimit)
      fail("mais de 200 mil valores; o estado cresce sem parar?");
    switch (lua_type(l, -1)) {
    case LUA_TNUMBER: {
      if (lua_isinteger(l, -1))
        return Json::Int64(lua_tointeger(l, -1));
      double x = lua_tonumber(l, -1);
      if (!std::isfinite(x))
        fail("número infinito ou NaN (divisão por zero?)");
      return x;
    }
    case LUA_TSTRING: {
      size_t size = 0;
      const char *s = lua_tolstring(l, -1, &size);
      if ((text += size) > textLimit)
        fail("mais de 4 MB de texto no estado");
      return std::string(s, size);
    }
    case LUA_TBOOLEAN:
      return bool(lua_toboolean(l, -1));
    case LUA_TTABLE:
      return table(depth);
    default:
      fail(std::string("tipo ") + luaL_typename(l, -1) +
           " não pode ser salvo (só número, texto, booleano e tabela)");
    }
  }
  J table(int depth) {
    if (depth >= nestingLimit)
      fail("tabela aninhada demais (referência circular?)");
    if (!lua_checkstack(l, 4))
      fail("pilha Lua esgotada");
    const lua_Integer n = lua_rawlen(l, -1);
    J v(n ? Json::arrayValue : Json::objectValue);
    lua_pushnil(l);
    while (lua_next(l, -2)) {
      const auto parent = path.size();
      if (n) {
        const auto k = lua_isinteger(l, -2) ? lua_tointeger(l, -2) : 0;
        if (k < 1 || k > n)
          fail("tabela mistura lista e chaves nomeadas, ou tem buracos");
        path += "[" + std::to_string(k) + "]";
        v[int(k - 1)] = value(depth + 1);
      } else {
        if (lua_type(l, -2) != LUA_TSTRING)
          fail("chave numérica esparsa; use lista contínua a partir de 1 ou "
               "chaves de texto");
        const std::string key = lua_tostring(l, -2);
        path += "." + key;
        v[key] = value(depth + 1);
      }
      path.resize(parent);
      lua_pop(l, 1);
    }
    return v;
  }
};
} // namespace
void push(lua_State *l, const J &v) { pushValue(l, v, 0); }
J read(lua_State *l, int depth) { return Reader{l}.value(depth); }
} // namespace adam
