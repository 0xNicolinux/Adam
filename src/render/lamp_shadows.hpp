#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "render/frame_data.hpp"

namespace adam {

// As sombras das lâmpadas que já estão no atlas. Uma lâmpada parada ilumina quase sempre as mesmas coisas
// paradas: a face em que nada mudou não é desenhada de novo.
class LampShadows {
 public:
  // O atlas não serve mais.
  void forget() { faces_ = {}; }
  // Marca com kept as vistas que ainda servem. Depois de saber tudo o que aparece nelas, e uma vez por
  // quadro. quick: a tela é rápida, e o que balança pode esperar mais.
  void keep(FrameInput& input, std::size_t firstView, std::uint64_t drawn, bool quick);

 private:
  struct Face {
    std::uint64_t signature = 0;
    float eyeX = 0, eyeZ = 0;  // de onde o planeta foi curvado
  };
  std::array<std::optional<Face>, lampSlots * 6> faces_;
};

}  // namespace adam
