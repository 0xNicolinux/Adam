#pragma once
#include <cstddef>

#include "render/quality.hpp"

namespace adam {

// Escolhe em que tamanho calcular a imagem, e com que qualidade, para a placa dar conta dos quadros pedidos.
// Desce depressa, sobe devagar, e só sobe quando a conta diz que cabe: assim não fica indo e voltando.
class Pacer {
 public:
  // milliseconds: quanto a placa levou no último quadro que terminou; 0 = ainda não se sabe. between: quanto
  // passou de um quadro ao outro. budget: quanto cada um pode levar. Devolve o lado da imagem calculada em
  // relação ao da mostrada.
  float next(double milliseconds, double between, double budget = 1000.0 / 60);
  [[nodiscard]] Preset level() const;

 private:
  std::size_t step_ = 0;
  double usual_ = 0;    // a média dos últimos quadros
  unsigned known_ = 0;  // quadros desde a última troca
  unsigned spare_ = 0;  // quadros seguidos em que o tamanho acima caberia
};

}  // namespace adam
