#include <lua.h>

#include <cstddef>
#include <expected>
#include <format>
#include <string>
#include <string_view>
#include <utility>

#include "base/error.hpp"
#include "estado/scene_file.hpp"
#include "script/values.hpp"
#include "script/vm.hpp"

namespace adam {
namespace {

// Os campos com nome da tabela no topo da pilha. Os outros, como os nomes dos componentes, ficam de fora.
Result<FieldValues> readFields(lua_State* L, const std::string& where) {
  if (!lua_istable(L, -1))
    return std::unexpected(Error{std::format("{}: os campos ficam em uma tabela", where)});
  FieldValues out;
  for (int at = lua_rawiter(L, -1, 0); at >= 0; at = lua_rawiter(L, -1, at)) {
    const std::string_view key =
        lua_type(L, -2) == LUA_TSTRING ? std::string_view(lua_tostring(L, -2)) : std::string_view();
    if (!key.empty() && key != "called" && key != "with") {
      auto value = readValue(L, -1);
      if (!value) {
        return std::unexpected(Error{std::format(
            "{}: {} é número, true ou false, texto, vector ou o nome de outro objeto", where, key)});
      }
      out.emplace_back(key, *std::move(value));
    }
    lua_pop(L, 2);
  }
  return out;
}

Result<SceneObject> readObject(lua_State* L, const std::string& where) {
  SceneObject out;
  auto fields = readFields(L, where);
  if (!fields) return std::unexpected(std::move(fields).error());
  out.fields = *std::move(fields);
  for (int i = 1; i <= lua_objlen(L, -1); ++i) {
    lua_rawgeti(L, -1, i);
    if (lua_type(L, -1) != LUA_TSTRING) {
      return std::unexpected(
          Error{std::format("{}: antes dos campos vêm os nomes dos componentes, como \"look\"", where)});
    }
    out.components.emplace_back(lua_tostring(L, -1));
    lua_pop(L, 1);
  }
  lua_rawgetfield(L, -1, "called");
  if (lua_type(L, -1) == LUA_TSTRING) out.called = lua_tostring(L, -1);
  lua_pop(L, 1);
  lua_rawgetfield(L, -1, "with");
  if (!lua_isnil(L, -1)) {
    const auto wrong = [&] {
      return std::unexpected(Error{
          std::format("{}: with muda peças da cena, como {}", where, "with = { lamp = { power = 3 } }")});
    };
    if (!lua_istable(L, -1)) return wrong();
    for (int at = lua_rawiter(L, -1, 0); at >= 0; at = lua_rawiter(L, -1, at)) {
      if (lua_type(L, -2) != LUA_TSTRING) return wrong();
      const std::string called = lua_tostring(L, -2);
      auto changes = readFields(L, std::format("{}, em with.{}", where, called));
      if (!changes) return std::unexpected(std::move(changes).error());
      out.changes[called] = *std::move(changes);
      lua_pop(L, 2);
    }
  }
  lua_pop(L, 1);
  return out;
}

Result<SceneFile> readTable(lua_State* L) {
  if (!lua_istable(L, -1))
    return std::unexpected(Error{"o arquivo precisa terminar com return { objects = { ... } }"});
  SceneFile out;
  lua_rawgetfield(L, -1, "state");
  if (!lua_isnil(L, -1)) {
    auto state = readFields(L, "state");
    if (!state) return std::unexpected(std::move(state).error());
    out.state = *std::move(state);
  }
  lua_pop(L, 1);
  lua_rawgetfield(L, -1, "objects");
  if (!lua_istable(L, -1)) return std::unexpected(Error{"falta objects, a lista dos objetos da cena"});
  const int count = lua_objlen(L, -1);
  out.objects.reserve(static_cast<std::size_t>(count));
  for (int i = 1; i <= count; ++i) {
    lua_rawgeti(L, -1, i);
    const std::string where = std::format("objeto {}", i);
    if (!lua_istable(L, -1)) return std::unexpected(Error{where + ": cada objeto é uma tabela"});
    auto object = readObject(L, where);
    if (!object) return std::unexpected(std::move(object).error());
    out.objects.push_back(*std::move(object));
    lua_pop(L, 1);
  }
  return out;
}

}  // namespace

Result<SceneFile> readSceneFile(const std::string& file, std::string_view source) {
  Vm vm(nullptr);
  if (auto done = vm.run(file, source, 1); !done) return std::unexpected(std::move(done).error());
  auto scene = readTable(vm.state());
  if (!scene) return std::unexpected(Error{std::move(scene).error().message, file});
  return scene;
}

}  // namespace adam
