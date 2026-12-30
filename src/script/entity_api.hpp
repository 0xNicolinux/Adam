#pragma once
#include <vector>

#include "base/asset.hpp"
#include "base/error.hpp"
#include "estado/family.hpp"
#include "estado/probe.hpp"
#include "estado/wave.hpp"
#include "estado/world.hpp"

struct lua_State;

namespace adam {

class Vm;

// O que as funções do script precisam alcançar. É o dono da Vm.
struct ScriptContext {
  World& world;
  Probe& probe;
  Stage& stage;
  Carver& carver;
  const WaveShape* wave = nullptr;  // vazio se o jogo não tem wave.luau
  std::vector<EntityId> found;      // reaproveitada por each()
  Vm* vm = nullptr;
  ReadAsset read;  // os arquivos que require() pede
  int calls = -1;  // a tabela calls das regras, guardada na Vm; LUA_NOREF se não há
};

// As referências a objetos, para as outras funções do ambiente. aliveAt lança o erro no script.
void pushEntity(lua_State* state, EntityId id);
[[nodiscard]] EntityId aliveAt(lua_State* state, int index);

// Põe no ambiente: spawn, each, hits, random, frame, entity, state e os campos dos objetos.
void openEntityApi(lua_State* state, const World& world);

// Põe no ambiente a tabela waves: as contas da onda, para as regras.
void openWaveApi(lua_State* state);

// Põe no ambiente a tabela physics: as buscas na cena, para as regras.
void openPhysicsApi(lua_State* state);

// Põe no ambiente a tabela scenes: abrir um arquivo de cena, achar as peças dele e os lugares de um mapa.
void openSceneApi(lua_State* state);

// carve.set, carve.get e carve.dig.
void openCarveApi(lua_State* state);

// Põe no ambiente require(), que traz outro arquivo das regras.
void openModuleApi(lua_State* state);

// Põe no ambiente after() e every(). stepTimers conta um passo e chama quem chegou a hora.
void openTimerApi(lua_State* state);
[[nodiscard]] Result<void> stepTimers(ScriptContext& context);

// Põe no ambiente play(), que toca um som solto.
void openSoundApi(lua_State* state);

}  // namespace adam
