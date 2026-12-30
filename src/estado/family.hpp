#pragma once
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/error.hpp"
#include "estado/schema.hpp"
#include "estado/world.hpp"

namespace adam {

// Quem pertence a quem: objetos presos a outros, e as cenas com as peças delas.
[[nodiscard]] std::vector<ComponentSpec> familyComponents();

// Leva cada objeto com child para o lugar dele em relação ao pai. Um corpo moved que já estava lá espera a
// física, para ir andando.
[[nodiscard]] Result<void> placeChildren(World& world);
// Logo antes da física: dá aos corpos moved a velocidade que os leva aonde o pai vai estar.
[[nodiscard]] Result<void> carryChildren(World& world);
// Depois dela: põe todos no lugar exato.
[[nodiscard]] Result<void> settleChildren(World& world);
// Destrói quem perdeu o pai ou a cena.
void dropOrphans(World& world);
// A peça com este nome, da cena dada ou de qualquer uma. Entre várias, a mais antiga no mundo.
[[nodiscard]] std::optional<EntityId> findPiece(const World& world, std::string_view called,
                                                std::optional<EntityId> scene);

// Quem abre as cenas em arquivo, para as regras.
class Stage {
 public:
  virtual ~Stage() = default;
  Stage() = default;
  Stage(const Stage&) = delete;
  Stage& operator=(const Stage&) = delete;

  // Cria uma cena e as peças dela na mesma hora. Destruí-la leva as peças junto.
  virtual Result<EntityId> open(const std::string& file, Vec3 at, Vec3 turn) = 0;
};

// Quem muda mapas e terrenos durante a partida, para as regras. Os pontos são da cena.
class Carver {
 public:
  virtual ~Carver() = default;
  Carver() = default;
  Carver(const Carver&) = delete;
  Carver& operator=(const Carver&) = delete;

  // Faz os pedaços de quem acabou de nascer, leva-os com ele e tira os de quem sumiu.
  virtual Result<void> step() = 0;
  // Troca o bloco que está em at; '.' o tira. Fora do mapa, nada acontece.
  virtual Result<void> set(EntityId carve, Vec3 at, char letter) = 0;
  // A letra do bloco de lá, ou '.'.
  virtual Result<char> get(EntityId carve, Vec3 at) = 0;
  // Afunda o chão em volta de at, até depth no meio; negativo o levanta.
  virtual Result<void> dig(EntityId carve, Vec3 at, float radius, float depth) = 0;
  // Abre um túnel de um ponto a outro. Onde ele sai do chão, fica a boca.
  virtual Result<void> bore(EntityId carve, Vec3 from, Vec3 to, float radius) = 0;
};

}  // namespace adam
