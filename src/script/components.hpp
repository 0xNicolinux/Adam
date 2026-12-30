#pragma once
#include <string>
#include <string_view>
#include <vector>

#include "base/error.hpp"
#include "estado/schema.hpp"

namespace adam {

// Lê components.luau, que devolve os componentes com o valor inicial de cada campo:
//   return { boat = { hp = 3, sunk = false, at = vector.zero, target = entity, name = "" } }
Result<std::vector<ComponentSpec>> readComponents(const std::string& file, std::string_view source);

}  // namespace adam
