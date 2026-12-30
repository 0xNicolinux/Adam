#pragma once
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>

#include "base/error.hpp"
#include "estado/world.hpp"

namespace adam {

// O mundo visto de fora por um nome escrito: "state.score", "hero.at.x" (hero é o called de uma peça),
// "#12.speed" (o lugar 12) e "state.boat.at", que segue uma referência.
[[nodiscard]] Result<nlohmann::json> valueAt(const World& world, std::string_view path);

// Os objetos com esse componente, cada um com id, called se tiver, e os campos do componente.
[[nodiscard]] Result<nlohmann::json> everyoneWith(const World& world, const std::string& component);

// {"state.score": 3, "hero.at.x": {">=": 10}}: vazio se tudo vale, ou o que não vale, escrito.
[[nodiscard]] Result<std::string> differs(const World& world, const nlohmann::json& wanted);

}  // namespace adam
