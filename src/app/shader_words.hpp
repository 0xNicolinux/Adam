#pragma once
#include <string>
#include <string_view>

namespace adam {

// O que o compilador de shaders reclamou, em português. O que não se conhece volta como veio, com o aviso.
[[nodiscard]] std::string shaderWords(std::string_view message);

}  // namespace adam
