#pragma once
#include <span>
#include <string_view>

#include "base/error.hpp"

namespace adam {

enum class Action { help, version };

// Lê os argumentos da linha de comando, sem o nome do programa.
[[nodiscard]] Result<Action> parseOptions(std::span<const std::string_view> args);

[[nodiscard]] std::string_view helpText();

}  // namespace adam
