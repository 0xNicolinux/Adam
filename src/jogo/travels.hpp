#pragma once
#include <vector>

#include "base/error.hpp"
#include "estado/probe.hpp"
#include "estado/world.hpp"

namespace adam {

// Escreve a velocidade de quem tem travel, antes de a física andar o passo.
[[nodiscard]] Result<void> stepTravels(World& world, Probe& probe, const std::vector<Crossing>& ferries);

}  // namespace adam
