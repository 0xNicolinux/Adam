#pragma once
#include <vector>

#include "estado/schema.hpp"

namespace adam {

// Onde cada objeto está. A física, o desenho e o som partem daqui.
[[nodiscard]] std::vector<ComponentSpec> placeComponents();
// O que aparece na tela. É só estado: quem desenha é o módulo render, e as regras rodam sem ele.
[[nodiscard]] std::vector<ComponentSpec> visualComponents();

}  // namespace adam
