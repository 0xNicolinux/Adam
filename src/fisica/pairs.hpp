#pragma once
// Primeiro, como o Jolt pede.
#include <Jolt/Jolt.h>
//
#include <Jolt/Math/MathTypes.h>
#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Collision/CollisionGroup.h>
#include <Jolt/Physics/Collision/GroupFilter.h>
#include <Jolt/Physics/Collision/Shape/Shape.h>

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "fisica/rows.hpp"

namespace adam {

// Quais corpos se tocam: os presos por uma junta, não; os de um grupo que o outro ignora, também não.
// Só muda fora de um passo: durante ele, várias threads leem.
class PairRules final : public JPH::GroupFilter {
 public:
  // Um bit por nome de grupo. Vazio se já houver nomes demais.
  std::optional<std::uint64_t> bitsOf(std::string_view names);

  // O que vale para o corpo deste lugar.
  struct Traits {
    std::uint64_t groups = 0, ignores = 0;
    std::uint32_t clan = 0;  // os do mesmo corpo caído não se tocam; 0: nenhum
    bool oneWay = false;
  };
  void put(std::uint32_t slot, const Traits& traits);
  [[nodiscard]] const Traits& of(std::uint32_t slot) const { return traits_[slot]; }

  void assignJoints(std::vector<std::uint64_t> pairs);
  [[nodiscard]] static std::uint64_t pair(std::uint32_t a, std::uint32_t b);

  [[nodiscard]] bool meet(std::uint32_t a, std::uint32_t b) const;
  [[nodiscard]] bool CanCollide(const JPH::CollisionGroup& a, const JPH::CollisionGroup& b) const override {
    return meet(a.GetGroupID(), b.GetGroupID());
  }

 private:
  std::vector<std::uint64_t> joints_;  // em ordem
  std::vector<Traits> traits_;
  std::map<std::string, std::uint64_t, std::less<>> names_;
};

// Quem encosta em um corpo oneWay. speed é a do meio dele.
struct Comer {
  const JPH::Shape& shape;
  JPH::RVec3 at;  // a origem da forma
  JPH::Quat turn;
  JPH::Vec3 speed;
  bool held = false;  // já se tocavam no passo anterior
};
// Verdadeiro se ele vem de cima: o pé está acima do alto do corpo, e não sobe em relação a ele. O alto de uma
// malha, que pode ter várias lajes, é o de onde os dois se tocam.
[[nodiscard]] bool landsOn(const JPH::Body& ledge, const Comer& comer, JPH::Vec3Arg touch);

[[nodiscard]] inline std::uint32_t slotOf(const JPH::Body& body) {
  return body.GetCollisionGroup().GetGroupID();
}

}  // namespace adam
