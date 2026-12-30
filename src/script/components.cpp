#include "script/components.hpp"

#include <lua.h>
#include <lualib.h>

#include <algorithm>
#include <cstddef>
#include <expected>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/error.hpp"
#include "estado/schema.hpp"
#include "script/values.hpp"
#include "script/vm.hpp"

namespace adam {

std::optional<Value> readValue(lua_State* L, int index) {
  switch (lua_type(L, index)) {
    case LUA_TNUMBER:
      return lua_tonumber(L, index);
    case LUA_TBOOLEAN:
      return lua_toboolean(L, index) != 0;
    case LUA_TVECTOR: {
      const float* v = lua_tovector(L, index);
      return Vec3{v[0], v[1], v[2]};
    }
    case LUA_TSTRING: {
      std::size_t size = 0;
      const char* text = lua_tolstring(L, index, &size);
      return std::string(text, size);
    }
    case LUA_TLIGHTUSERDATA:
      return EntityId{};
    default:
      return std::nullopt;
  }
}

namespace {

constexpr int entityMark = 1;

bool validName(std::string_view name) {
  const auto letter = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; };
  return !name.empty() && letter(name[0]) &&
         std::ranges::all_of(name, [&](char c) { return letter(c) || (c >= '0' && c <= '9'); });
}

// Com a tabela de campos no topo da pilha.
Result<std::vector<FieldSpec>> readFields(lua_State* L, const std::string& component) {
  std::vector<FieldSpec> fields;
  for (int at = lua_rawiter(L, -1, 0); at >= 0; at = lua_rawiter(L, -1, at)) {
    if (lua_type(L, -2) != LUA_TSTRING || !validName(lua_tostring(L, -2))) {
      return std::unexpected(Error{std::format("{}: os campos precisam de nome, como hp = 3", component)});
    }
    std::string name = lua_tostring(L, -2);
    auto value = readValue(L, -1);
    if (!value) {
      return std::unexpected(Error{
          std::format("{}.{}: um campo começa com número, true ou false, texto, vector ou entity; recebeu {}",
                      component, name, luaL_typename(L, -1))});
    }
    fields.push_back({std::move(name), *std::move(value)});
    lua_pop(L, 2);
  }
  return fields;
}

Result<std::vector<ComponentSpec>> readTable(lua_State* L) {
  if (!lua_istable(L, -1)) return std::unexpected(Error{"o arquivo precisa terminar com return { ... }"});
  std::vector<ComponentSpec> components;
  for (int at = lua_rawiter(L, -1, 0); at >= 0; at = lua_rawiter(L, -1, at)) {
    if (lua_type(L, -2) != LUA_TSTRING || !validName(lua_tostring(L, -2)) || !lua_istable(L, -1)) {
      return std::unexpected(Error{"cada componente é um nome com uma tabela, como boat = { hp = 3 }"});
    }
    std::string name = lua_tostring(L, -2);
    auto fields = readFields(L, name);
    if (!fields) return std::unexpected(std::move(fields).error());
    components.push_back({std::move(name), *std::move(fields)});
    lua_pop(L, 2);
  }
  return components;
}

}  // namespace

Result<std::vector<ComponentSpec>> readComponents(const std::string& file, std::string_view source) {
  Vm vm(nullptr);
  lua_pushlightuserdatatagged(vm.state(), nullptr, entityMark);
  lua_setglobal(vm.state(), "entity");
  if (auto done = vm.run(file, source, 1); !done) return std::unexpected(std::move(done).error());
  auto components = readTable(vm.state());
  if (!components) return std::unexpected(Error{std::move(components).error().message, file});
  return components;
}

}  // namespace adam
