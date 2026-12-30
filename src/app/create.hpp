#pragma once
#include <string>

#include "base/error.hpp"

namespace adam {

// Cria um projeto vazio que já roda: chão, luz e uma bola que anda com as setas.
[[nodiscard]] Result<void> createGame(const std::string& folder);

}  // namespace adam
