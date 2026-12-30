#pragma once
#include <memory>
#include <string>
#include <vector>

#include "base/error.hpp"
#include "estado/block_map.hpp"
#include "estado/family.hpp"
#include "estado/schema.hpp"
#include "estado/world.hpp"
#include "jogo/block_grid.hpp"
#include "jogo/library.hpp"

namespace adam {

// Mantém os pedaços de cada mapa e terreno que muda (carve). Não guarda nada: o que mudou está no nome de
// cada pedaço, que é um campo dele, e por isso a foto leva tudo.
class Carvings final : public Carver {
 public:
  Carvings(World& world, Library& library) : world_(world), library_(library) {}

  Result<void> step() override;
  Result<void> set(EntityId carve, Vec3 at, char letter) override;
  Result<char> get(EntityId carve, Vec3 at) override;
  Result<void> dig(EntityId carve, Vec3 at, float radius, float depth) override;
  Result<void> bore(EntityId carve, Vec3 from, Vec3 to, float radius) override;

 private:
  Result<void> open(EntityId carve);
  Result<void> openMap(EntityId carve, const std::string& file);
  Result<void> openGround(EntityId carve, const std::string& file);
  Result<void> makePiece(EntityId carve, const std::string& name, Vec3 offset, bool ledges);
  Result<void> grow(EntityId carve, const BlockMap& map, Cell cell);
  // O pedaço passa a ser este: muda a aparência e o corpo dele.
  Result<void> become(EntityId piece, const std::string& name);
  [[nodiscard]] Result<std::shared_ptr<const BlockMap>> mapOf(EntityId carve);
  [[nodiscard]] std::vector<EntityId> piecesOf(EntityId carve) const;

  World& world_;
  Library& library_;
};

}  // namespace adam
