#pragma once
struct lua_State;

namespace adam {
// adam.physics(s [, gravidade]): um passo de 1/60 s de Box2D para as entidades com o
// campo physics. O mundo é refeito a partir do estado a cada chamada, então save e
// replay não dependem de nada escondido no solver.
int physics(lua_State *l);
} // namespace adam
