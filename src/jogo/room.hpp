#pragma once
#include <optional>

#include "base/error.hpp"
#include "estado/probe.hpp"
#include "estado/schema.hpp"
#include "estado/world.hpp"

namespace adam {

// Onde quem caiu cabe de pé.
class Room {
 public:
  Room(const World& world, Probe& probe, EntityId id);

  // Onde fica o meio do corpo de pé com o chão embaixo deste ponto, se couber ali. wide pede também folga
  // em volta, para ele não bater a cabeça enquanto sobe.
  Result<std::optional<Vec3>> at(Vec3 low, bool wide);
  // O lugar livre mais perto, sem parede no caminho.
  Result<std::optional<Vec3>> near(Vec3 low);

 private:
  [[nodiscard]] bool minds(EntityId other) const;
  Result<std::optional<float>> floorUnder(Vec3 from, float depth);
  Result<bool> isOpen(Vec3 from, Vec3 to);

  const World& world_;
  Probe& probe_;
  EntityId id_;
  Vec3 size_;
  bool flat_ = false;
};

}  // namespace adam
