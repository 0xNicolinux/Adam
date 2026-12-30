#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

#include "interface/interface.hpp"
#include "jogo/controls.hpp"
#include "jogo/game.hpp"
#include "plataforma/window.hpp"

namespace adam {

// Reparte os botões entre as telas e as regras. Com uma tela aberta, setas, alavanca, confirmar e ponteiro
// são dela; o resto, como Escape, continua chegando às regras.
class Navigator {
 public:
  // As ações deste passo: as dos botões e as que as telas pediram.
  Input read(Game& game, Interface& screens, Window& window);

 private:
  static constexpr std::size_t keyCount = 5;
  void mutePressed(const Controls& controls);

  std::uint64_t front_ = 0;
  std::array<int, keyCount> held_{};  // há quantos passos cada tecla está apertada
};

// Leva o que se digitou ao campo de texto que tem o foco, no jogo ou no inspetor.
void writeTo(Interface& screens, Window& window);
// Para as telas: o botão de cada ação no aparelho que a pessoa está usando. "confirm" é o que escolhe nelas.
[[nodiscard]] Interface::Hands handsOf(Game& game);

}  // namespace adam
