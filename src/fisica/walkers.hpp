#pragma once
// Primeiro, como o Jolt pede.
#include <Jolt/Jolt.h>
//
#include <Jolt/Math/Vec3.h>
#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/StateRecorder.h>

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <vector>

#include "estado/schema.hpp"
#include "estado/world.hpp"
#include "fisica/jolt_world.hpp"
#include "fisica/rows.hpp"

namespace adam {

// Os personagens: quem tem walker. Eles andam antes da simulação, um de cada vez e em ordem de objeto. O
// corpo de cada um vai atrás e é o que o resto da física vê.
class Walkers {
 public:
  Walkers(JoltWorld& jolt, const Columns& rows);
  ~Walkers();
  Walkers(const Walkers&) = delete;
  Walkers& operator=(const Walkers&) = delete;

  // O que as colunas pedem. fresh: o corpo acabou de ser feito.
  void put(EntityId id, const BodyRow& body, const WalkerRow& how, JPH::Body& real, bool fresh);
  void drop(std::uint32_t slot);
  // Um passo de todos. Os toques novos vão para jolt.hits.
  void step(const World& world, Vec3 gravity);
  // O resultado nas colunas, e em pose, para a próxima conversa.
  void writeBack(World& world, EntityId id, BodyPose& pose) const;

  [[nodiscard]] std::size_t count() const { return all_.size(); }
  void save(JPH::StateRecorder& memory) const;
  void restore(JPH::StateRecorder& memory);

 private:
  class Walker;
  JoltWorld& jolt_;
  const Columns& rows_;
  std::map<std::uint32_t, std::unique_ptr<Walker>> all_;  // por lugar do objeto
};

}  // namespace adam
