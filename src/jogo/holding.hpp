#pragma once
#include <cstddef>
#include <vector>

#include "base/error.hpp"
#include "estado/model.hpp"
#include "estado/moves.hpp"
#include "estado/probe.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"
#include "estado/world.hpp"
#include "jogo/actors.hpp"

namespace adam {

// As mãos de quem anda devagar: uma pousa no corrimão ao lado dele, ou corre pela parede. É só aparência, com
// memória de um passo para o outro.
class Handholds {
 public:
  // Muda a pose, no modelo. busy são as pontas que as regras já levam a algum lugar.
  Result<void> step(const World& world, EntityId id, Probe& probe, const Moves& moves, const ModelFile& model,
                    const Whereabouts& where, const std::vector<std::size_t>& busy,
                    std::vector<Placed>& placed);

 private:
  struct Hand {
    Vec3 goal;            // no modelo
    Vec3 point{0, 0, 1};  // para onde vão os dedos
    float grip = 0;
  };
  std::vector<Hand> hands_;  // na ordem dos limbs que são mãos
};

}  // namespace adam
