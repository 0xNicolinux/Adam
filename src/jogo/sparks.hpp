#pragma once
#include <cstdint>
#include <map>
#include <optional>
#include <vector>

#include "base/error.hpp"
#include "estado/probe.hpp"
#include "estado/spark.hpp"
#include "estado/world.hpp"

namespace adam {

// As partículas que batem nas coisas. O voo de cada uma é traçado inteiro quando ela nasce, com a cena como
// está. É só aparência: lê o mundo e nunca escreve nele.
class Sparks {
 public:
  // Acompanha a partida até o passo atual. Sem ground, elas voam sem bater.
  Result<void> follow(const World& world, Probe* ground);
  [[nodiscard]] const std::vector<SparkTrail>& trails() const { return trails_; }

 private:
  std::vector<SparkTrail> trails_;
  std::map<std::uint32_t, std::int64_t> newest_;  // o número da última traçada de cada emissor
  std::optional<std::uint64_t> frame_;            // o último passo acompanhado
};

}  // namespace adam
