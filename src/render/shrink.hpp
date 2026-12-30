#pragma once
#include <cstdint>
#include <vector>

#include "base/image.hpp"

namespace adam {

// O que os números de uma imagem são. A média de duas cores e a de dois números são contas diferentes, e do
// relevo e do acabamento só dois canais contam.
// around: a luz do céu em volta, de um .hdr (skylight.hpp).
enum class Meaning : std::uint8_t { color, relief, finish, around };

// O que fazer com a opacidade ao reduzir. grown: ela aumenta, para folhas e grades finas não sumirem ao
// longe. plain: é a média, como na interface, em que uma chapa opaca precisa continuar opaca.
enum class Holes : std::uint8_t { grown, plain };

// A imagem e cada metade seguinte, até um ponto só: a placa lê a do tamanho em que ela aparece na tela.
[[nodiscard]] std::vector<Image> shrink(Image image, Meaning meaning, Holes holes = Holes::grown);

}  // namespace adam
