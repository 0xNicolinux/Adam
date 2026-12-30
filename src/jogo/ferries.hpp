#pragma once
#include <vector>

#include "base/error.hpp"
#include "estado/probe.hpp"
#include "estado/world.hpp"

namespace adam {

// Leva cada ferry de uma ponta à outra, e diz por onde os caminhos podem contar com elas.
[[nodiscard]] Result<std::vector<Crossing>> stepFerries(World& world);

}  // namespace adam
