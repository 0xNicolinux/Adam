#pragma once
#include <cstdint>

#include "estado/model.hpp"
#include "jogo/bores.hpp"
#include "jogo/relief.hpp"

namespace adam {

// O terreno como um modelo comum, em pedaços. O canto dele fica em (0, 0, 0); as linhas da imagem vão para
// +z.
[[nodiscard]] ModelFile modelOf(const Relief& relief);
// O mesmo chão para a física.
[[nodiscard]] Solid solidOf(const Relief& relief);

// O pedaço de um terreno que muda, a partir do quadrado em column e row, contado do canto dele mesmo.
[[nodiscard]] ModelFile chunkOf(const Relief& relief, std::uint32_t column, std::uint32_t row,
                                const GroundEdits& edits);
[[nodiscard]] Solid solidOf(const Relief& relief, std::uint32_t column, std::uint32_t row,
                            const GroundEdits& edits);

}  // namespace adam
