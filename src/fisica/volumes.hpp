#pragma once
// Primeiro, como o Jolt pede.
#include <Jolt/Jolt.h>
//
#include <Jolt/Physics/Collision/Shape/Shape.h>

#include <array>
#include <map>

namespace adam {

// Um corpo dividido em oito, para a água empurrar cada parte. As medidas são as do meio da massa dele.
struct Volume {
  struct Part {
    JPH::Vec3 at{0, 0, 0};    // onde ela pesa para virar o corpo o mesmo que inteira
    JPH::Vec3 half{0, 0, 0};  // o tamanho dela, do meio para fora
    float share = 0;          // quanto do corpo ela é
  };
  std::array<Part, 8> parts;
};

// Um hull conta pelo que há dentro dele: a proa fina de um barco empurra menos que a popa larga. As outras
// formas contam pela caixa em volta.
class Volumes {
 public:
  const Volume& of(const JPH::Shape& shape);
  // Esquece as formas que nenhum corpo usa mais.
  void tidy();

 private:
  struct Known {
    JPH::ShapeRefC shape;
    Volume volume;
  };
  std::map<const JPH::Shape*, Known> known_;
  Volume box_;
};

}  // namespace adam
