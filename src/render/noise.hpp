#pragma once
#include <vector>

#include "base/image.hpp"

namespace adam {

// Sorteios fixos para o ruído dos shaders, que se repetem a cada 256 casas. Vermelho e verde são duas
// fatias seguidas em profundidade; azul e alfa são independentes.
[[nodiscard]] Image noiseTable();

// As ondinhas do vento na água, que se repetem sem emenda, e cada metade seguinte. Vermelho e verde são a
// inclinação para os dois lados, azul a altura, e alfa a inclinação ao quadrado: a média dela diz o que uma
// metade perdeu.
[[nodiscard]] std::vector<Image> rippleTable();

}  // namespace adam
