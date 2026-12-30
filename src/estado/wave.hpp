#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "base/error.hpp"
#include "estado/schema.hpp"
#include "estado/swell.hpp"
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
  // size multiplica o corte inteiro: 1 é o tamanho em que ele foi escrito.
  [[nodiscard]] Sample sample(double u, double age, double size = 1) const;
  // Quantos pedaços retos por ponto medem o comprimento da água, aqui e no desenho.
  static constexpr std::uint32_t skinCuts = 6;
  // A posição de u ao longo da água. Na praia, parada, é a própria distância do corte.
  [[nodiscard]] double skin(double u, double age, double size = 1) const;
  // Entre que distâncias o corte cabe, em qualquer idade. Fora delas o mar é plano.
  [[nodiscard]] double first() const { return first_; }
  [[nodiscard]] double last() const { return last_; }

 private:
  std::uint32_t ages_ = 0, points_ = 0;
  std::vector<Vec3> net_;
  double first_ = 0, last_ = 0;
};

// A onda de um objeto: o corte varrido ao longo da crista, que corre no eixo x do mar. Ela anda para o +z
// dele. O mar é a cena girada em volta da origem; sem giro, os dois são iguais.
struct Wave {
  const WaveShape* shape = nullptr;
  Vec3 at;          // no mar
  double age = 0;   // idade da quebra em at
  double peel = 0;  // quanto a idade cai por metro, na direção de +x
  double size = 1;
  double facing = 1, aside = 0;   // cosseno e seno do giro
  double travel = 0, aging = 0;   // por segundo
  double low = -1e9, high = 1e9;  // que parte do mar é dela, em z: a dali para trás é da onda seguinte
  EntityId id = {};
  double ragged = 0;  // quanto a idade varia ao longo da crista
  Swells swells = {};

  [[nodiscard]] Vec3 toSea(Vec3 world) const;
  [[nodiscard]] Vec3 toWorld(Vec3 sea) const;
  [[nodiscard]] double ageAt(double x) const;
  // Quanto a idade muda por metro de x.
  [[nodiscard]] double ageSlope(double x) const;
};

struct WavePoint {
  Vec3 at, normal;  // a normal aponta para fora da água
  double foam = 0;
  // Comprimento da água até a praia, somado à posição da onda. Um ponto grudado na água o conserva
  // enquanto a onda passa: é assim que espuma e rastro sobem pela parede.
  double skin = 0;
};

// As ondas do mar, da mais perto da praia à mais longe, com a parte de cada uma. Todas têm o mesmo giro.
[[nodiscard]] Result<std::vector<Wave>> readSea(const World& world, const WaveShape& shape);
// Põe as ondas em ordem e diz que parte do mar é de cada uma.
[[nodiscard]] Result<std::vector<Wave>> arrange(std::vector<Wave> waves);
// Quanto somar ao skin da onda index, para a água continuar sem emenda da onda da frente até a dela.
[[nodiscard]] double skinShift(std::span<const Wave> sea, std::size_t index, double x);

// x é o lugar ao longo da crista, no mar.
[[nodiscard]] WavePoint wavePoint(const Wave& wave, double u, double x);
// O u do ponto da onda mais perto de um ponto da cena, no corte que passa por ele. Com hint, procura só ali
// em volta: dentro do tubo, o chão e o teto ficam quase à mesma distância.
[[nodiscard]] double waveNear(const Wave& wave, Vec3 world, std::optional<double> hint);
// Quanto falta até a água acima de um ponto da cena. Vazio a céu aberto; dentro do tubo sempre há um número.
[[nodiscard]] std::optional<double> waveOver(const Wave& wave, Vec3 world);

}  // namespace adam
