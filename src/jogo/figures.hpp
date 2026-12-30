#pragma once
#include <cstdint>
#include <map>
#include <optional>
#include <vector>

#include "animacao/pose.hpp"
#include "animacao/strands.hpp"
#include "base/error.hpp"
#include "estado/model.hpp"
#include "estado/moves.hpp"
#include "estado/probe.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"
#include "estado/world.hpp"
#include "jogo/actors.hpp"
#include "jogo/footing.hpp"
#include "jogo/holding.hpp"
#include "jogo/library.hpp"

namespace adam {

// A pose de cada modelo com esqueleto. É só aparência: lê o mundo e nunca escreve nele.
class Figures {
 public:
  explicit Figures(Library& library) : library_(library) {}

  // Algum modelo mudou no disco: os fios e as poses eram do esqueleto antigo.
  void restart();
  // Acompanha a partida até o passo atual. ground responde onde está o chão embaixo de cada pé; sem ele, os
  // pés ficam no plano do corpo.
  Result<void> follow(const World& world, Probe* ground = nullptr);
  [[nodiscard]] const std::vector<FigurePose>& poses() const { return poses_; }

 private:
  // O que um personagem leva de um passo para o outro.
  struct Body {
    EntityId id;
    Strands strands;
    Footholds feet;
    Handholds hands;
  };

  static Result<void> act(const World& world, EntityId id, const Moves& moves, const ModelFile& model,
                          const Whereabouts& where, Probe* ground, const Posture& posture, Body& body,
                          std::vector<Placed>& placed);

  Library& library_;
  std::map<std::uint32_t, Body> bodies_;
  std::vector<FigurePose> poses_;
  std::optional<std::uint64_t> frame_;  // o último passo acompanhado
};

}  // namespace adam
