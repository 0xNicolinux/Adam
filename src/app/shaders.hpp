#pragma once
#include <string>

#include "app/folder.hpp"
#include "render/customs.hpp"

namespace adam {

// Compila os shaders de um jogo e guarda o resultado em .adam/shaders, dentro da pasta dele. Sem o compilador
// por perto, como em um jogo empacotado, usa o que está guardado. A pasta precisa durar mais que a resposta.
[[nodiscard]] MakeShader shaderMaker(Folder& folder);

// O arquivo define uma das funções que a engine chama; sem elas, ele só serve para outros o incluírem.
[[nodiscard]] bool hasHooks(const std::string& source);

}  // namespace adam
