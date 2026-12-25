#pragma once
#include <vector>

#include "estado/schema.hpp"

namespace adam {

// Os componentes que a física lê e escreve. Todo jogo os tem.
[[nodiscard]] std::vector<ComponentSpec> physicsComponents();

}  // namespace adam
