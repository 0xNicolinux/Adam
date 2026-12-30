#pragma once
#include <array>
#include <cstddef>
#include <optional>
#include <vector>

#include "estado/schema.hpp"
#include "estado/world.hpp"

namespace adam {

// A água em volta de um ponto.
struct WaterPoint {
  double depth = 0;    // metros até a superfície, para dentro dela; negativo, o ponto está no ar
  Vec3 normal;         // para fora da água
  Vec3 speed;          // para onde ela anda ali, em metros por segundo
  bool still = false;  // é de pool, onde os anéis aparecem, e não do mar
};

// Uma onda da água parada, em relação à maior: comprimento, altura, desvio do rumo e fase.
struct PoolWave {
  double size, height, aside, phase;
};
inline constexpr std::array<PoolWave, 7> poolWaves = {
    {{.size = 1, .height = 0.3, .aside = 0.2, .phase = 0},
     {.size = 0.71, .height = 0.22, .aside = -0.45, .phase = 2.1},
     {.size = 0.53, .height = 0.17, .aside = 0.75, .phase = 4.4},
     {.size = 0.37, .height = 0.12, .aside = -0.95, .phase = 1.3},
     {.size = 0.26, .height = 0.09, .aside = 0.35, .phase = 5.2},
     {.size = 0.19, .height = 0.06, .aside = -0.15, .phase = 3.6},
     {.size = 0.13, .height = 0.04, .aside = 1.15, .phase = 0.7}}};

// Uma água parada ou de rio, em um instante. A superfície é a que shaders/pool.slang desenha.
class Basin {
 public:
  Basin(const World& world, EntityId id);

  // Vazio fora da caixa, vista de cima, e abaixo do fundo dela.
  [[nodiscard]] std::optional<WaterPoint> at(Vec3 point) const;

 private:
  struct Ripple {
    double x = 0, z = 0, k = 0, turn = 0, height = 0;  // rumo, giro por metro, giro de agora e altura
    double pace = 0;                                   // giro por segundo
  };
  struct Ring {
    double x = 0, z = 0, age = 0, height = 0;
  };
  struct Surface {
    double height = 0, slopeX = 0, slopeZ = 0;
    double alongX = 0, alongZ = 0, up = 0;  // a velocidade da água
  };
  static constexpr std::size_t rippleCount = poolWaves.size();

  void addRipples(const World& world, EntityId id, double seconds);
  void addRings(const World& world, double seconds);
  [[nodiscard]] Surface surface(double x, double z) const;

  Vec3 at_, right_, up_, forward_, half_;  // half_.y é a fundura inteira
  double flowX_ = 0, flowZ_ = 0;
  double longest_ = 1, seconds_ = 0;  // o comprimento da maior onda e o relógio
  std::array<Ripple, rippleCount> ripples_{};
  std::vector<Ring> rings_;
};

}  // namespace adam
