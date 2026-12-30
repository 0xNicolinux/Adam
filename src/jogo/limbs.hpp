#pragma once
#include <vector>

#include "base/error.hpp"
#include "estado/model.hpp"
#include "estado/moves.hpp"
#include "estado/probe.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"
#include "estado/world.hpp"
#include "jogo/actors.hpp"
#include "jogo/library.hpp"

namespace adam {

// Quem ficou com limp vira um corpo para cada pedaço, presos uns aos outros, e o objeto vai com o do meio.
// Roda antes de endStep e da física, com a pose do passo anterior.
[[nodiscard]] Result<void> stepLimbs(World& world, Library& library, Probe& probe);

// Onde os pedaços deixaram cada osso, no modelo.
[[nodiscard]] Result<std::vector<Placed>> fallenPose(const World& world, EntityId id, const Moves& moves,
                                                     const ModelFile& model, const Whereabouts& where);

}  // namespace adam
