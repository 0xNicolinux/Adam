#pragma once
#include <cstdint>
#include <optional>

#include "render/scene.hpp"

namespace adam {

// Entre estes dois instantes a câmera pulou, em vez de andar.
[[nodiscard]] bool jumped(const View& before, const View& now);
// O mesmo para um objeto: ninguém anda tanto em um sexagésimo de segundo.
[[nodiscard]] bool jumped(Vec3 before, Vec3 now);

// Os dois últimos passos. A tela pode mostrar mais quadros por segundo do que as regras dão passos.
class Timeline {
 public:
  // A cena a mostrar: part vai de 0, o passo anterior, a 1, o mais novo.
  Scene at(Scene latest, std::uint64_t frame, float part);

 private:
  struct Moment {
    Scene scene;
    std::uint64_t frame = 0;
  };
  std::optional<Moment> earlier_, latest_;
};

}  // namespace adam
