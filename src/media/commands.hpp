#pragma once
struct lua_State;

namespace adam {
class Canvas;
// Registra em Lua os comandos de desenho documentados em docs/api.md.
void bindCommands(lua_State *l, Canvas &canvas);
} // namespace adam
