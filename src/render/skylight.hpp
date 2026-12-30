#pragma once
#include "base/hdr.hpp"
#include "gpu/gpu.hpp"

namespace adam {

// A luz do céu em volta, pronta para a placa: 512 por 256 pontos, e cada metade seguinte mostra o que uma
// superfície mais fosca vê. A sexta, de 16 por 8, é a luz que chega a uma superfície virada para cada lado.
// O sol é cortado: ele já é a luz direta. Quem lê é skyAround, em shaders/scene.slang.
[[nodiscard]] PackedImage skyLevels(const Light& photo);

}  // namespace adam
