#include "script/tables.hpp"

#include <lua.h>

#include <cstddef>
#include <expected>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/error.hpp"
#include "estado/schema.hpp"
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

Result<Controls> readControls(const std::string& file, std::string_view source) {
  Vm vm(nullptr);
  lua_State* L = vm.state();
  if (auto done = vm.run(file, source, 1); !done) return std::unexpected(std::move(done).error());
  const auto wrong = [&] {
    return std::unexpected(
        Error{R"(o arquivo devolve as ações e suas teclas, como { jump = { "Space" } })", file});
  };
  if (!lua_istable(L, -1)) return wrong();
  Controls controls;
  for (int at = lua_rawiter(L, -1, 0); at >= 0; at = lua_rawiter(L, -1, at)) {
    if (lua_type(L, -2) != LUA_TSTRING || !lua_istable(L, -1)) return wrong();
    std::vector<std::string>& keys = controls[lua_tostring(L, -2)];
    for (int i = 1; i <= lua_objlen(L, -1); ++i) {
      lua_rawgeti(L, -1, i);
      if (lua_type(L, -1) != LUA_TSTRING) return wrong();
      keys.emplace_back(lua_tostring(L, -1));
      lua_pop(L, 1);
    }
    lua_pop(L, 2);
  }
  return controls;
}

}  // namespace adam
