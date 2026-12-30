#pragma once
// Primeiro, como o Jolt pede.
#include <Jolt/Jolt.h>
//
#include <Jolt/Geometry/AABox.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

#include "fisica/jolt_world.hpp"

namespace adam {

// Um trecho cheio de uma coluna, de low a high.
struct Slab {
  float low = 0, high = 0;
  bool stands = false;  // dá para ficar de pé em cima
  float steep = 0;      // quanto o alto sobe por metro, se é uma rampa em que se fica
  bool thin = false;    // uma laje: só segura quem vem de cima
};

// Como o mundo é cortado em colunas.
struct FloorKind {
  float cell = 0.2F;          // lado de cada coluna, em metros
  float cosSlope = 0.64F;     // a rampa mais íngreme em que se fica de pé
  std::uint64_t ignores = 0;  // grupos que não contam
  bool sideways = false;      // colunas ao longo de z, para quem voa em um plano 2D
  auto operator<=>(const FloorKind&) const = default;

  // Onde uma coluna começa. As divisas ficam fora dos números redondos, onde as paredes costumam estar:
  // assim, cada parede cai dentro de uma coluna, e não entre duas.
  [[nodiscard]] float start(int column) const { return (static_cast<float>(column) + 0.37F) * cell; }
  [[nodiscard]] int column(float at) const {
    return static_cast<int>(std::clamp(std::floor((at / cell) - 0.37F), -farthest, farthest));
  }
  static constexpr float farthest = 1e9F;  // cabe em um int, com folga para os vizinhos
};

// Um quadrado de side por side colunas.
class FloorTile {
 public:
  static constexpr int side = 32;
  [[nodiscard]] std::span<const Slab> at(int column, int row) const {
    const std::size_t i = (static_cast<std::size_t>(row) * side) + static_cast<std::size_t>(column);
    return std::span(blocks_).subspan(firsts_[i], firsts_[i + 1] - firsts_[i]);
  }
  // O lugar do primeiro desta coluna entre todos os do quadrado.
  [[nodiscard]] std::uint32_t first(int column, int row) const {
    return firsts_[(static_cast<std::size_t>(row) * side) + static_cast<std::size_t>(column)];
  }
  [[nodiscard]] std::size_t size() const { return blocks_.size(); }

 private:
  friend class Floors;
  std::vector<std::uint32_t> firsts_;
  std::vector<Slab> blocks_;  // em cada coluna, de baixo para cima
};

// O que não se move na cena, em colunas, para achar caminhos. Cada quadrado é feito na primeira vez em que
// alguém precisa dele e refeito se um corpo parado mudar ali. É só uma conta guardada: o que ela responde
// depende apenas da cena de agora, então não entra na foto.
class Floors {
 public:
  explicit Floors(const JoltWorld& jolt) : jolt_(jolt) {}

  [[nodiscard]] const FloorTile& tile(const FloorKind& kind, int column, int row);
  // Joga tudo fora se já há quadrados demais. Só entre duas buscas: elas guardam referências.
  void trim();
  // Um corpo parado nasceu, mudou ou sumiu nesta caixa.
  void forget(const JPH::AABox& box);

 private:
  static constexpr std::size_t mostTiles = 4096;
  using Tiles = std::map<std::pair<int, int>, std::unique_ptr<FloorTile>>;

  [[nodiscard]] std::unique_ptr<FloorTile> build(const FloorKind& kind, int column, int row) const;

  const JoltWorld& jolt_;
  std::map<FloorKind, Tiles> kinds_;
  std::size_t count_ = 0;
};

}  // namespace adam
