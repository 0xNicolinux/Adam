#pragma once
#include <optional>
#include <string_view>

#include "estado/model.hpp"

namespace adam {

// As formas que já vêm na engine, de um metro de fora a fora. Vazio se o nome não for de nenhuma.
[[nodiscard]] std::optional<ModelPart> builtInModel(std::string_view name);

}  // namespace adam
