#pragma once
#include <string>
#include <string_view>

#include "base/error.hpp"

namespace adam {

// O arquivo .luau compilado, para o jogo entregue não levar o texto. Os erros continuam dizendo a linha.
[[nodiscard]] Result<std::string> compileRules(const std::string& file, std::string_view source,
                                               std::string_view note);

}  // namespace adam
