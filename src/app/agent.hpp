#pragma once
#include "app/options.hpp"
#include "base/error.hpp"

namespace adam {

// Joga por texto: lê um pedido por linha na entrada e escreve uma resposta por linha na saída, até a
// entrada fechar. Os pedidos estão em jogo/agent.hpp.
[[nodiscard]] Result<void> runAgent(const Options& options);

}  // namespace adam
