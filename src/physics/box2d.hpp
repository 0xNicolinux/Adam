#pragma once
#include "core/json.hpp"

namespace adam {
// Avança as entidades com "physics" em um passo de 1/60 s.
void stepBoxes(J &entities);
} // namespace adam
