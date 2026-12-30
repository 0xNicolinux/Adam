#pragma once
#include "base/error.hpp"
#include "estado/probe.hpp"
#include "estado/world.hpp"

namespace adam {

// Avança um passo das câmeras prontas e escreve em state o que a que filma vê. É parte da partida: replay e
// foto continuam iguais.
[[nodiscard]] Result<void> stepCameras(World& world, Probe& probe);

}  // namespace adam
