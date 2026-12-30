#pragma once
#include "app/options.hpp"
#include "base/error.hpp"

namespace adam {

// Confere um jogo: joga cada fita de tapes/, olha o que ela esperava, repete a segunda metade a partir de uma
// foto e abre todas as cenas. Com --shots, grava o começo, o meio e o fim de cada fita.
[[nodiscard]] Result<void> runCheck(const Options& options);

}  // namespace adam
