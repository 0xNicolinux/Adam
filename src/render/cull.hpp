#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "estado/schema.hpp"
#include "render/frame_data.hpp"
#include "render/matrix.hpp"

namespace adam {

// Os planos que cercam o que uma matriz mostra. Um ponto está dentro se a conta de cada um dá 0 ou mais.
class Sight {
 public:
  explicit Sight(const Matrix& clip);
  // Falso só se a esfera está toda fora.
  [[nodiscard]] bool sees(const Ball& ball) const;

 private:
  std::array<Row, 6> planes_{};
};

// Quanto uma malha pode se afastar da forma inteira sem que se note: base metros, e mais each a cada metro de
// distância de eye.
struct Slack {
  float base = 0, each = 0;
  Vec3 eye = {};
};
// A versão mais leve que serve.
[[nodiscard]] std::uint32_t levelFor(const Batch& batch, const Ball& ball, const Slack& slack);

// Os objetos que aparecem por ali, acrescentados a input.order. within limita a quem toca essa esfera, e
// shades é para uma sombra: inclui os que deixam ver através e pula os que não fazem sombra. Com within, o
// que brilha encostado no meio dela não entra: é o vidro da própria lâmpada, e não faz sombra dela. O que tem
// raio menor que smallest fica de fora.
[[nodiscard]] std::vector<Drawing> pick(FrameInput& input, const Sight& sight,
                                        const std::optional<Ball>& within, bool shades, const Slack& slack,
                                        float smallest = 0);

}  // namespace adam
