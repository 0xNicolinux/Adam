#pragma once
#include "app/options.hpp"
#include "base/error.hpp"

namespace adam {

// Joga sem janela, som ou placa de vídeo.
Result<void> runHeadless(const Options& options);

}  // namespace adam
