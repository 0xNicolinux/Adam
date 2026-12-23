#pragma once
struct lua_State;

namespace adam {
class Canvas;
// Registra em Lua os comandos de desenho documentados em docs/api.md.
void bindEffects(lua_State *l, Canvas &canvas); // layer, light, glow, mesh, vignette
void bindStage(lua_State *l, Canvas &canvas);   // stage, card, puff, streak, terrain, static
void bindCommands(lua_State *l, Canvas &canvas);
} // namespace adam
