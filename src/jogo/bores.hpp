#pragma once
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "estado/model.hpp"
#include "estado/schema.hpp"
#include "estado/terrain.hpp"
#include "jogo/relief.hpp"

namespace adam {

// Os túneis de um pedaço de terreno, em letras e números, para caber no nome dele. Os pontos são contados do
// canto do terreno, em centímetros.
[[nodiscard]] std::string writeBores(std::span<const Bore> bores);
[[nodiscard]] std::optional<std::vector<Bore>> readBores(std::string_view text);
// Como o túnel volta do texto: com os números arredondados.
[[nodiscard]] Bore rounded(const Bore& bore);

// Tudo o que mudou em um pedaço de terreno: as alturas e os túneis furados nele.
struct GroundEdits {
  Dents dents;
  std::vector<Bore> bores;

  explicit GroundEdits(std::uint32_t side) : dents(side) {}
  [[nodiscard]] std::string text() const;
  [[nodiscard]] bool read(std::string_view text);
};

// Um retângulo do terreno, em quadrados contados do canto dele.
struct GroundPatch {
  std::uint32_t column = 0, row = 0, across = 0, along = 0;
};
// Este túnel mexe com este retângulo?
[[nodiscard]] bool reaches(const Bore& bore, const Relief& relief, const GroundPatch& patch);
// O chão deste retângulo com os túneis abertos: a superfície furada onde eles saem dela, e as paredes, o teto
// e o piso por dentro. Os pontos são contados do canto do terreno. Nos de dentro, u vem com 2 a mais: é como
// o shader sabe que ali é caverna.
[[nodiscard]] ModelPart boredPart(const Relief& relief, const GroundPatch& patch, const Dents* dents,
                                  std::span<const Bore> bores);

}  // namespace adam
