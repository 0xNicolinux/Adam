#pragma once
#include "estado/world.hpp"
#include "script/script.hpp"

namespace adam {

// O mundo para por state.hitPause segundos: nem as regras nem a física andam; a câmera ainda treme. Quem
// chama com o que o jogador fez recebe true se este passo é de pausa. O que ele tocou nela espera em
// state.hitPauseTaps.
[[nodiscard]] bool holdsForHit(World& world, const Input& input);
// O que o jogador faz agora, com o que tocou durante a pausa.
[[nodiscard]] Input afterHit(World& world, const Input& input);

}  // namespace adam
