#pragma once
#include <cstdint>
#include <vector>

#include "estado/schema.hpp"
#include "estado/world.hpp"

namespace adam {

// Os anéis que quem boia faz em pool ao cair, balançar e passar. São objetos com waterRing, que a engine cria
// e apaga: assim a água desenhada, a que empurra os corpos e a foto da partida são a mesma.
class Wakes {
 public:
  explicit Wakes(const Schema& schema);

  // Como um corpo mexe a água neste passo.
  struct Stir {
    EntityId by;
    Vec3 at;          // na superfície
    float rise = 0;   // a que velocidade ele sobe ou desce em relação à água
    float slide = 0;  // e desliza nela
    float wide = 0;   // o tamanho dele, em metros
  };

  // Apaga os que já sumiram.
  void settle(World& world);
  void stir(World& world, const Stir& stir);

 private:
  std::uint64_t mask_ = 0;
  std::uint32_t at_ = 0, from_ = 0, height_ = 0, by_ = 0, waves_ = 0, last_ = 0;
  std::size_t alive_ = 0;  // os que a engine fez e ainda aparecem, contados em settle
  std::vector<EntityId> found_;
};

}  // namespace adam
