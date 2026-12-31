#pragma once
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "app/pen.hpp"
#include "base/error.hpp"
#include "base/image.hpp"
#include "render/overlay.hpp"
#include "render/renderer.hpp"

namespace adam {

// A abertura da Adam, que toca antes de todo jogo aberto em uma janela. Um pó de letras flutua no escuro, se
// junta e forma a maçã. Um sopro a acende, a mordida abre uma luz, e a câmera entra por ela até o jogo, que
// já está do outro lado. O instante é em quadros de 1/60 s. Nada nela chega às regras nem à partida.
class Opening {
 public:
  static constexpr float gather = 60, breath = 168, leaf = 180, bite = 244, name = 266, enter = 358,
                         dive = 62;
  // Quando ela termina.
  static constexpr float whole = enter + dive;

  static Result<Opening> open(Renderer& renderer);
  // O som, em um arquivo FLAC, do primeiro quadro até um pouco depois do último.
  [[nodiscard]] static std::span<const std::byte> sound();

  // A abertura por cima do que o jogo já mostra. Vale até a próxima chamada.
  const Overlay& over(const Overlay& game, Extent size, float time);

 private:
  struct Cell {
    Point at, away;  // away: para onde ela voa com a mordida
    char letter = '0', grain = 0;
    bool leaf = false, bitten = false, edge = false;
    float a = 0, b = 0;      // dois sorteios fixos
    float shade = 0;         // quanta luz ela recebe, de 0 a 1
    float lit = 0, far = 0;  // quando o sopro chega, e a distância até o meio da mordida
    float rim = 0;           // da borda da mordida até ela
    float flesh = 0;
    Point from;        // onde ela flutua antes de partir, na folha
    float leaves = 0;  // quando parte
  };
  struct Span {
    float row = 0, from = 0, to = 0, lit = 0;
  };
  struct Bit {
    Point at;
    char letter = '0';
    float a = 0, b = 0;
  };
  // Onde a mordida aparece na folha, e quantas vezes maior.
  struct Camera {
    Point at;
    float zoom = 1;
    [[nodiscard]] Point see(Point point) const;
  };

  explicit Opening(OverlayImage letters);
  void add(int row, int column, char letter, bool leaf);
  static Camera cameraAt(float time, float breathing);
  void halo(Pen& pen, const Camera& camera, float time, float breathing) const;
  static void light(Pen& pen, const Camera& camera, float time);
  void apple(Pen& pen, const Camera& camera, float time, float breathing) const;
  static void grain(Pen& pen, const Camera& camera, const Cell& cell, float time);
  void loose(Pen& pen, const Camera& camera, float time) const;

  OverlayImage letters_;
  std::vector<Cell> cells_;
  std::vector<Span> spans_;
  std::vector<Bit> bits_;
  Overlay overlay_;
};

}  // namespace adam
