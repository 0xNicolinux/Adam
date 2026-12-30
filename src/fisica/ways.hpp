#pragma once
#include <cstdint>

#include "estado/probe.hpp"
#include "fisica/floors.hpp"

namespace adam {

// O menor caminho de um lugar a outro, a pé, saltando ou se deixando cair. ignores é o de errand, já em bits.
[[nodiscard]] Route findRoute(Floors& floors, const Errand& errand, std::uint64_t ignores);

}  // namespace adam
