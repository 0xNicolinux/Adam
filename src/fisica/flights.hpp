#pragma once
#include <cstdint>

#include "estado/probe.hpp"
#include "fisica/floors.hpp"

namespace adam {

// O caminho de quem voa em 3D: reto, se der; senão, em volta e por cima do que não se move.
[[nodiscard]] Route findFlight(Floors& floors, const Errand& errand, std::uint64_t ignores);

}  // namespace adam
