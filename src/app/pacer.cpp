#include "app/pacer.hpp"

#include <array>
#include <cstddef>

#include "render/quality.hpp"

namespace adam {
namespace {

// Abaixo de metade do lado, o antisserrilhado não reconstrói os detalhes.
// Antes de a imagem ficar borrada, caem os efeitos que menos fazem falta.
struct Step {
  float side;
  Preset level;
  double weight;  // quanto o nível custa em relação ao alto, na mesma imagem
};
constexpr std::array<Step, 10> steps{{{.side = 1, .level = Preset::high, .weight = 1},
                                      {.side = 0.9F, .level = Preset::high, .weight = 1},
                                      {.side = 0.8F, .level = Preset::high, .weight = 1},
                                      {.side = 0.8F, .level = Preset::medium, .weight = 0.8},
                                      {.side = 0.71F, .level = Preset::medium, .weight = 0.8},
                                      {.side = 0.63F, .level = Preset::medium, .weight = 0.8},
                                      {.side = 0.63F, .level = Preset::low, .weight = 0.65},
                                      {.side = 0.56F, .level = Preset::low, .weight = 0.65},
                                      {.side = 0.5F, .level = Preset::low, .weight = 0.65},
                                      {.side = 0.5F, .level = Preset::minimum, .weight = 0.5}}};
// Que parte do quadro a placa pode ocupar. Sobra uma folga para o sistema e para as cenas que mudam depressa.
constexpr double tooMuch = 0.87;
constexpr double wanted = 0.75;
// Uma placa que passa boa parte do quadro parada baixa o próprio relógio, e o tempo dela engana.
constexpr double busy = 0.6;
// Os primeiros quadros depois de uma troca ainda são do tamanho antigo, ou pagam as imagens novas.
constexpr unsigned settling = 6;
constexpr unsigned sure = 20;
constexpr unsigned patience = 120;

// O pior caso: tudo custa pela área.
double ratio(std::size_t from, std::size_t to) {
  const double side = static_cast<double>(steps.at(to).side) / static_cast<double>(steps.at(from).side);
  return side * side * steps.at(to).weight / steps.at(from).weight;
}

}  // namespace

Preset Pacer::level() const { return steps.at(step_).level; }

float Pacer::next(double milliseconds, double between, double budget) {
  if (milliseconds <= 0) return steps.at(step_).side;
  ++known_;
  if (known_ <= settling) return steps.at(step_).side;
  // Um quadro sozinho que demorou não é sinal de nada.
  usual_ = known_ == settling + 1 ? milliseconds : usual_ + ((milliseconds - usual_) * 0.1);
  if (known_ < sure) return steps.at(step_).side;
  const std::size_t before = step_;
  const bool holding = milliseconds > between * busy;
  while (holding && step_ + 1 < steps.size() && usual_ * ratio(before, step_) > tooMuch * budget) ++step_;
  spare_ = before > 0 && usual_ * ratio(before, before - 1) < wanted * budget ? spare_ + 1 : 0;
  if (spare_ > patience) --step_;
  if (step_ != before) known_ = spare_ = 0;
  return steps.at(step_).side;
}

}  // namespace adam
