#pragma once
#include <span>
#include <vector>

#include "base/error.hpp"
#include "estado/model.hpp"
#include "estado/moves.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"
#include "estado/world.hpp"
#include "jogo/actors.hpp"

namespace adam {

// Quem se levanta: da pose em que caiu até stands, a de quem está de pé. Os pés vão para baixo do corpo, as
// mãos empurram o chão, e só então o quadril sobe.
[[nodiscard]] Result<std::vector<Placed>> risingPose(const World& world, EntityId id, const Moves& moves,
                                                     const ModelFile& model, const Whereabouts& where,
                                                     std::span<const Placed> stands);

// Para onde fica virado quem se levanta do jeito em que o corpo está: de costas no chão, olha para os
// próprios pés; de bruços, para onde está a cabeça.
[[nodiscard]] double yawToRise(const ModelFile& model, const Moves& moves, std::span<const Placed> fallen,
                               double yaw);

}  // namespace adam
