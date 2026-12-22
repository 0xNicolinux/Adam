#pragma once
#include "stage.hpp"
#include <string>

namespace adam::studio {
// --play: partida 3D pelo agente, em janela ou só para captura.
void play(Stage &stage, const std::string &dir, bool agent,
          const std::string &shot, bool validate);
} // namespace adam::studio
