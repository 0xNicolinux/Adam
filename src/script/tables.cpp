#include "script/tables.hpp"

#include <lua.h>

#include <cstddef>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/error.hpp"
#include "estado/schema.hpp"
#include "estado/texts.hpp"
#include "estado/wave.hpp"
#include "script/vm.hpp"

namespace adam {

Result<WaveShape> readWaveShape(const std::string& file, std::string_view source) {
  Vm vm(nullptr);
  lua_State* L = vm.state();
  if (auto done = vm.run(file, source, 1); !done) return std::unexpected(std::move(done).error());
  const auto wrong = [&] {
    return std::unexpected(
        Error{"o arquivo devolve uma lista de idades, cada uma com uma lista de vector.create(distância, "
              "altura, espuma)",
              file});
  };
  if (!lua_istable(L, -1)) return wrong();
  std::vector<std::vector<Vec3>> ages(static_cast<std::size_t>(lua_objlen(L, -1)));
  for (std::size_t i = 0; i < ages.size(); ++i) {
    lua_rawgeti(L, -1, static_cast<int>(i) + 1);
    if (!lua_istable(L, -1)) return wrong();
    ages[i].resize(static_cast<std::size_t>(lua_objlen(L, -1)));
    for (std::size_t j = 0; j < ages[i].size(); ++j) {
      lua_rawgeti(L, -1, static_cast<int>(j) + 1);
      const float* v = lua_tovector(L, -1);
      if (v == nullptr) return wrong();
      ages[i][j] = {v[0], v[1], v[2]};
      lua_pop(L, 1);
    }
    lua_pop(L, 1);
  }
  auto shape = WaveShape::build(ages);
  if (!shape) return std::unexpected(Error{shape.error().message, file});
  return shape;
}

namespace {

// A lista de nomes no topo da pilha.
std::optional<std::vector<std::string>> readNames(lua_State* L) {
  if (!lua_istable(L, -1)) return std::nullopt;
  std::vector<std::string> names;
  for (int i = 1; i <= lua_objlen(L, -1); ++i) {
    lua_rawgeti(L, -1, i);
    if (lua_type(L, -1) != LUA_TSTRING) return std::nullopt;
    names.emplace_back(lua_tostring(L, -1));
    lua_pop(L, 1);
  }
  return names;
}

// Os botões de uma ação, no topo da pilha.
std::optional<Control> readControl(lua_State* L) {
  if (!lua_istable(L, -1)) return std::nullopt;
  Control out;
  for (const auto& [name, target] :
       {std::pair{"minus", &out.minus}, {"plus", &out.plus}, {"axis", &out.axis}}) {
    lua_rawgetfield(L, -1, name);
    if (!lua_isnil(L, -1)) {
      auto names = readNames(L);
      if (!names) return std::nullopt;
      *target = *std::move(names);
      out.number = true;
    }
    lua_pop(L, 1);
  }
  auto press = readNames(L);
  if (!press || (out.number && !press->empty())) return std::nullopt;
  out.press = *std::move(press);
  return out;
}

}  // namespace

Result<Controls> readControls(const std::string& file, std::string_view source) {
  Vm vm(nullptr);
  lua_State* L = vm.state();
  if (auto done = vm.run(file, source, 1); !done) return std::unexpected(std::move(done).error());
  const auto wrong = [&] {
    return std::unexpected(
        Error{R"(o arquivo devolve as ações e seus botões, como { jump = { "Space", "pad:a" }, )"
              R"(steer = { minus = { "Left" }, plus = { "Right" }, axis = { "pad:leftx" } } })",
              file});
  };
  if (!lua_istable(L, -1)) return wrong();
  Controls controls;
  for (int at = lua_rawiter(L, -1, 0); at >= 0; at = lua_rawiter(L, -1, at)) {
    if (lua_type(L, -2) != LUA_TSTRING) return wrong();
    auto control = readControl(L);
    if (!control) return wrong();
    controls[lua_tostring(L, -2)] = *std::move(control);
    lua_pop(L, 2);
  }
  return controls;
}

Result<Texts> readTexts(const std::string& language, const std::string& file, std::string_view source) {
  Vm vm(nullptr);
  lua_State* L = vm.state();
  if (auto done = vm.run(file, source, 1); !done) return std::unexpected(std::move(done).error());
  const auto wrong = [&] {
    return std::unexpected(Error{R"(o arquivo devolve os textos por chave, como { play = "Jogar", )"
                                 R"(waves = { one = "{n} onda", other = "{n} ondas" } })",
                                 file});
  };
  if (!lua_istable(L, -1)) return wrong();
  Texts out{.language = language, .phrases = {}};
  for (int at = lua_rawiter(L, -1, 0); at >= 0; at = lua_rawiter(L, -1, at)) {
    if (lua_type(L, -2) != LUA_TSTRING) return wrong();
    Phrase& phrase = out.phrases[lua_tostring(L, -2)];
    if (lua_istable(L, -1)) {
      lua_rawgetfield(L, -1, "one");
      lua_rawgetfield(L, -2, "other");
      if (lua_type(L, -1) != LUA_TSTRING || lua_type(L, -2) != LUA_TSTRING) return wrong();
      phrase = {.one = lua_tostring(L, -2), .other = lua_tostring(L, -1)};
      lua_pop(L, 2);
    } else if (lua_type(L, -1) == LUA_TSTRING) {
      phrase.other = lua_tostring(L, -1);
    } else {
      return wrong();
    }
    lua_pop(L, 2);
  }
  return out;
}

}  // namespace adam
