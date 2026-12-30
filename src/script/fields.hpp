#pragma once
#include <lua.h>

#include <string>

#include "estado/schema.hpp"

namespace adam {

// Campos simples da tabela no topo da pilha. Um tipo errado conta como ausente e zera good.
struct Fields {
  lua_State* L;
  bool good = true;

  template <class Read>
  void read(const char* name, int type, Read take) {
    lua_rawgetfield(L, -1, name);
    if (lua_type(L, -1) == type) {
      take();
    } else if (!lua_isnil(L, -1)) {
      good = false;
    }
    lua_pop(L, 1);
  }
  void text(const char* name, std::string& out) {
    read(name, LUA_TSTRING, [&] { out = lua_tostring(L, -1); });
  }
  void number(const char* name, float& out) {
    read(name, LUA_TNUMBER, [&] { out = static_cast<float>(lua_tonumber(L, -1)); });
  }
  void vector(const char* name, Vec3& out) {
    read(name, LUA_TVECTOR, [&] {
      const float* v = lua_tovector(L, -1);
      out = {v[0], v[1], v[2]};
    });
  }
  void flag(const char* name, bool& out) {
    read(name, LUA_TBOOLEAN, [&] { out = lua_toboolean(L, -1) != 0; });
  }
};

}  // namespace adam
