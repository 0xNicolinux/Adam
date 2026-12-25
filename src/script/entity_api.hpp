#pragma once
#include <vector>

#include "estado/world.hpp"

struct lua_State;

namespace adam {

// O que as funções do script precisam alcançar. É o dono da Vm.
struct ScriptContext {
  World& world;
  std::vector<EntityId> found;  // reaproveitada por each()
};

// Põe no ambiente: spawn, each, hits, random, frame, entity, state e os campos dos objetos.
void openEntityApi(lua_State* state, const World& world);

}  // namespace adam
