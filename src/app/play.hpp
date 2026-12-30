#pragma once
#include "app/options.hpp"
#include "base/error.hpp"

namespace adam {

// Joga em uma janela, em tempo real. Com --steps, um passo por quadro desenhado, para testes.
[[nodiscard]] Result<void> runWindow(const Options& options);

}  // namespace adam
