#pragma once
#include <cstdint>
#include <optional>
#include <vector>

#include "base/error.hpp"
#include "estado/model.hpp"
#include "estado/probe.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"
#include "estado/world.hpp"
#include "jogo/actors.hpp"

namespace adam {

// Os pés de quem anda, no chão que há embaixo de cada um: em uma escada ou ladeira, um fica mais alto que o
// outro, e o corpo desce até o mais baixo alcançar. É só aparência, com memória de um passo para o outro.
class Footholds {
 public:
  // Muda a pose, no modelo, de um ator com walker.
  Result<void> step(const World& world, EntityId id, Probe& probe, const ModelFile& model,
                    const Whereabouts& where, std::vector<Placed>& placed);

 private:
  struct Foot {
    float lift = 0;
    Vec3 normal{0, 1, 0};
  };
  std::vector<Foot> feet_;       // na ordem dos ossos que pisam
  std::optional<float> height_;  // do plano em que ele parece pisar, no mundo: não salta em cada degrau
  float share_ = 0;              // quanto os pés obedecem ao chão: no ar, nada
};

}  // namespace adam
