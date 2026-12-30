#pragma once
#include <optional>
#include <string>

#include "app/options.hpp"
#include "base/error.hpp"

namespace adam {

// Monta em options.pack uma pasta pronta para entregar: o executável com o nome do jogo, os arquivos dele em
// jogo/, já com os shaders e as imagens preparados, e as licenças.
[[nodiscard]] Result<void> packGame(const Options& options);

// A pasta do jogo que está ao lado deste executável, se ele foi empacotado.
[[nodiscard]] std::optional<std::string> packedGame();

// As licenças do que está dentro do executável.
[[nodiscard]] std::string licensesText();

}  // namespace adam
