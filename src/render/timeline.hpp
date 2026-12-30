#pragma once
#include <cstdint>
#include <optional>

#include "render/scene.hpp"

namespace adam {

// Entre estes dois instantes a câmera pulou, em vez de andar.
[[nodiscard]] bool jumped(const View& before, const View& now);
// O mesmo para um objeto: ninguém anda tanto em um sexagésimo de segundo, a não ser junto com a câmera.
// carried é o quanto ela andou entre os dois instantes.
[[nodiscard]] bool jumped(Vec3 before, Vec3 now, Vec3 carried);
// Um sprite que se virou: troca de lado de uma vez, sem passar pelo perfil.
[[nodiscard]] bool mirrored(const Look& before, const Look& now);

// Os dois últimos passos. A tela pode mostrar mais quadros por segundo do que as regras dão passos.
class Timeline {
 public:
  // A cena a mostrar: part vai de 0, o passo anterior, a 1, o mais novo.
  Scene at(Scene latest, std::uint64_t frame, float part);
  // A do passo que já está aqui, em outro instante. Vazio se ele não está.
  [[nodiscard]] std::optional<Scene> again(std::uint64_t frame, float part) const;

 private:
  struct Moment {
    Scene scene;
    std::uint64_t frame = 0;
    Vec3 pace = {};  // quanto a câmera andou por passo até aqui, mesmo em um corte
  };
  [[nodiscard]] Scene shown(const Moment& latest, float part) const;
  std::optional<Moment> earlier_, latest_;
};

}  // namespace adam
