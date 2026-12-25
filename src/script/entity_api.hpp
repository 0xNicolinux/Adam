#pragma once
#include <vector>

#include "estado/wave.hpp"
#include "estado/world.hpp"

struct lua_State;

namespace adam {

// O que as funções do script precisam alcançar. É o dono da Vm.
struct ScriptContext {
  World& world;
  const WaveShape* wave = nullptr;  // vazio se o jogo não tem wave.luau
  std::vector<EntityId> found;      // reaproveitada por each()
};

// As referências a objetos, para as outras funções do ambiente. aliveAt lança o erro no script.
void pushEntity(lua_State* state, EntityId id);
[[nodiscard]] EntityId aliveAt(lua_State* state, int index);

// Põe no ambiente: spawn, each, hits, random, frame, entity, state e os campos dos objetos.
void openEntityApi(lua_State* state, const World& world);

// Põe no ambiente a tabela waves: as contas da onda, para as regras.
void openWaveApi(lua_State* state);

}  // namespace adam
