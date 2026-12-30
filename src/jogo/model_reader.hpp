#pragma once
#include <string_view>

#include "base/error.hpp"
#include "estado/model.hpp"

namespace adam {

// Lê um modelo .glb (glTF 2.0 em um arquivo só): malhas, texturas, um esqueleto e seus movimentos.
// Campos nossos em "extras", descritos em docs/modelos.md: planted, gaze e helper em um osso; soft em um
// material; capsules, strands e ties no arquivo.
[[nodiscard]] Result<ModelFile> readModel(std::string_view file);

}  // namespace adam
