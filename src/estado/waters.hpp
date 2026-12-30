#pragma once
#include <optional>
#include <vector>

#include "base/error.hpp"
#include "estado/pool.hpp"
#include "estado/schema.hpp"
#include "estado/wave.hpp"
#include "estado/world.hpp"

namespace adam {

// Toda a água da cena em um instante: o mar e o que há de pool.
class Waters {
 public:
  // shape é vazio se o jogo não tem wave.luau.
  static Result<Waters> read(const World& world, const WaveShape* shape);

  [[nodiscard]] bool empty() const { return basins_.empty() && sea_.empty(); }
  // A água em que o ponto está mais fundo, ou a que está embaixo dele. Vazio onde não há água.
  // hint guarda onde, no corte da onda, o ponto anterior estava: pontos vizinhos se acham mais depressa.
  [[nodiscard]] std::optional<WaterPoint> at(Vec3 point, std::optional<double>* hint = nullptr) const;

 private:
  [[nodiscard]] WaterPoint atSea(Vec3 point, std::optional<double>* hint) const;

  std::vector<Basin> basins_;
  std::vector<Wave> sea_;
};

}  // namespace adam
