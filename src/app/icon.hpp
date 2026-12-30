#pragma once
#include <string>

#include "base/error.hpp"
#include "base/image.hpp"

namespace adam {

// Põe a imagem como ícone de um .exe, guardado inteiro em program. O que não é um .exe volta como veio.
[[nodiscard]] Result<void> putIcon(std::string& program, const Image& icon);

}  // namespace adam
