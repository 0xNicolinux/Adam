#pragma once
#include <optional>
#include <vector>

#include "base/error.hpp"
#include "estado/probe.hpp"
#include "estado/world.hpp"
#include "fisica/jolt_world.hpp"

namespace adam {

// As buscas de Probe no mundo físico. A resposta não depende da ordem em que os corpos nasceram.
[[nodiscard]] Result<std::vector<Finding>> searchAlong(const JoltWorld& jolt, const Path& path,
                                                       bool onlyFirst);
[[nodiscard]] Result<std::vector<EntityId>> searchInside(const JoltWorld& jolt, const Zone& zone);

}  // namespace adam
