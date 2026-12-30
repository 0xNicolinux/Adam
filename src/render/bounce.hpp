#pragma once
#include <cstdint>

#include "render/frame_data.hpp"
#include "render/scene.hpp"

namespace adam {

// A cena em blocos: cinco cubos em volta do que a câmera olha, cada um com o dobro do lado do anterior e o
// mesmo número de blocos. Iguais em shaders/grid.slang.
constexpr std::uint32_t gridSide = 64;
constexpr std::uint32_t gridTiles = 8;  // fatias por fileira na imagem
// A imagem dividida em quadradinhos deste lado: os vazios não gastam nada.
constexpr std::uint32_t patchSide = 8;
constexpr std::uint32_t patches = gridSide * gridSide * gridSide * 6 / (patchSide * patchSide);
// Quatro números por face, seis faces por bloco, e um por quadradinho.
constexpr std::uint64_t blockBytes =
    ((std::uint64_t{gridSide} * gridSide * gridSide * 6 * 4) + patches) * sizeof(std::uint32_t);

// Escolhe onde os cubos ficam e o que entra em cada um.
void addGrid(const View& view, FrameInput& input);

}  // namespace adam
