#pragma once
#include <vector>

#include "base/image.hpp"

namespace adam {

// O que os números de uma imagem são. A média de duas cores e a de duas direções são contas diferentes.
enum class Meaning : bool { color, direction };

// A imagem e cada metade seguinte, até um ponto só: a placa lê a do tamanho em que ela aparece na tela.
[[nodiscard]] std::vector<Image> shrink(Image image, Meaning meaning);

}  // namespace adam
