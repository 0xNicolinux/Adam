#pragma once
#include <string>

#include "app/folder.hpp"
#include "estado/schema.hpp"
#include "jogo/controls.hpp"
#include "jogo/game.hpp"

namespace adam {

// Os tipos do que as regras alcançam, na língua de definições do Luau: as funções da engine, cada campo de
// cada componente e as ações de controls.luau. Com eles, o editor completa os nomes e aponta o errado antes
// de jogar.
[[nodiscard]] std::string describeTypes(const Schema& schema, const Controls& controls);

// Põe em dia .adam/types.d.lua, na pasta do jogo. Se ela não deixa gravar, o jogo segue sem isso.
void putTypes(const Folder& folder, Game& game);

}  // namespace adam
