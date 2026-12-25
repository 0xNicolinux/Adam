#pragma once
#include <cstdint>
#include <optional>
#include <vector>

#include "base/error.hpp"
#include "estado/schema.hpp"
#include "estado/world.hpp"

namespace adam {

// O corte de uma onda que quebra, da ondulação à espuma: uma fileira de pontos por idade. O desenho e
// as regras leem estes mesmos números, então o tubo que se vê é o tubo que conta.
class WaveShape {
 public:
  // Cada ponto é (distância na direção da praia, altura, espuma de 0 a 1), do mar aberto até a praia.
  // As pontas precisam estar na altura zero: dali em diante o mar segue plano.
  static Result<WaveShape> build(const std::vector<std::vector<Vec3>>& ages);

  [[nodiscard]] std::uint32_t ages() const { return ages_; }
  [[nodiscard]] std::uint32_t points() const { return points_; }
  [[nodiscard]] const std::vector<Vec3>& net() const { return net_; }

  // Um ponto do corte e como ele muda. u anda pelos pontos, de 0 a points() - 1, e fora disso segue no
  // plano. A curva passa perto dos pontos, sem quinas (B-spline cúbica), nos dois sentidos.
  struct Sample {
    double across = 0, height = 0, foam = 0;
    double acrossByU = 0, heightByU = 0, acrossByAge = 0, heightByAge = 0;
  };
  [[nodiscard]] Sample sample(double u, double age) const;
  // Quantos pedaços retos por ponto medem o comprimento da água, aqui e no desenho.
  static constexpr std::uint32_t skinCuts = 6;
  // A posição de u ao longo da água. Na praia, parada, é a própria distância do corte.
  [[nodiscard]] double skin(double u, double age) const;

 private:
  std::uint32_t ages_ = 0, points_ = 0;
  std::vector<Vec3> net_;
};

// A onda de um objeto: o corte varrido ao longo da crista, que corre no eixo x. Ela anda para +z.
struct Wave {
  const WaveShape* shape = nullptr;
  Vec3 at;
  double age = 0;   // idade da quebra em at
  double peel = 0;  // quanto a idade cai por metro, na direção de +x

  [[nodiscard]] double ageAt(double x) const { return age - (peel * (x - static_cast<double>(at.x))); }
};

struct WavePoint {
  Vec3 at, normal;  // a normal aponta para fora da água
  double foam = 0;
  // Comprimento da água até a praia, somado à posição da onda. Um ponto grudado na água o conserva
  // enquanto a onda passa: é assim que espuma e rastro sobem pela parede.
  double skin = 0;
};

[[nodiscard]] Wave readWave(const World& world, const WaveShape& shape, EntityId id);

[[nodiscard]] WavePoint wavePoint(const Wave& wave, double u, double x);
// O u do ponto da onda mais perto de point, no corte que passa por ele. Com hint, procura só ali em
// volta: dentro do tubo, o chão e o teto ficam quase à mesma distância.
[[nodiscard]] double waveNear(const Wave& wave, Vec3 point, std::optional<double> hint);
// Quanto falta até a água acima de point. Vazio a céu aberto; dentro do tubo sempre há um número.
[[nodiscard]] std::optional<double> waveOver(const Wave& wave, Vec3 point);

}  // namespace adam
