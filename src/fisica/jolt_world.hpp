#pragma once
// Primeiro, como o Jolt pede.
#include <Jolt/Jolt.h>
//
#include <Jolt/Core/JobSystem.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Body/BodyID.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayer.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/Collision/ObjectLayer.h>
#include <Jolt/Physics/PhysicsSystem.h>

#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

#include "estado/schema.hpp"
#include "estado/world.hpp"
#include "fisica/pairs.hpp"

namespace adam {

// Duas camadas bastam: o que nunca se move não precisa ser comparado entre si.
constexpr JPH::ObjectLayer fixedLayer = 0;
constexpr JPH::ObjectLayer movingLayer = 1;

class Layers final : public JPH::BroadPhaseLayerInterface {
 public:
  [[nodiscard]] JPH::uint GetNumBroadPhaseLayers() const override { return 2; }
  [[nodiscard]] JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer layer) const override {
    return JPH::BroadPhaseLayer(static_cast<JPH::BroadPhaseLayer::Type>(layer));
  }
};

class LayerFilter final : public JPH::ObjectVsBroadPhaseLayerFilter {
 public:
  [[nodiscard]] bool ShouldCollide(JPH::ObjectLayer a, JPH::BroadPhaseLayer b) const override {
    return a == movingLayer || b.GetValue() == movingLayer;
  }
};

class PairFilter final : public JPH::ObjectLayerPairFilter {
 public:
  [[nodiscard]] bool ShouldCollide(JPH::ObjectLayer a, JPH::ObjectLayer b) const override {
    return a == movingLayer || b == movingLayer;
  }
};

// Junta os toques novos de um passo, que as threads entregam fora de ordem, e deixa passar por baixo de quem
// é oneWay.
class HitCollector final : public JPH::ContactListener {
 public:
  HitCollector(const PairRules& rules, const JPH::PhysicsSystem& system) : rules_(&rules), system_(&system) {}

  JPH::ValidateResult OnContactValidate(const JPH::Body& a, const JPH::Body& b, JPH::RVec3Arg base,
                                        const JPH::CollideShapeResult& result) override;
  void OnContactAdded(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& manifold,
                      JPH::ContactSettings& settings) override;
  void add(Hit hit);
  // Pares de lugares que outra conta já entregou neste passo.
  void mute(std::vector<std::uint64_t> pairs);
  // Entrega os toques em ordem de objeto e esvazia a lista.
  void take(std::vector<Hit>& out);

 private:
  const PairRules* rules_;
  const JPH::PhysicsSystem* system_;
  std::vector<std::uint64_t> muted_;  // em ordem
  std::mutex mutex_;
  std::vector<Hit> hits_;
};

// O Jolt montado com os limites, as camadas e as threads que a Adam usa.
struct JoltWorld {
  static constexpr JPH::uint maxBodies = 1U << 16U;
  static constexpr JPH::uint maxPairs = 1U << 15U;
  static constexpr JPH::uint maxContacts = 1U << 14U;

  explicit JoltWorld(unsigned threads);

  Layers layers;
  LayerFilter layerFilter;
  PairFilter pairFilter;
  JPH::Ref<PairRules> rules;
  HitCollector hits;
  JPH::TempAllocatorImplWithMallocFallback scratch;
  std::unique_ptr<JPH::JobSystem> jobs;
  JPH::PhysicsSystem system;
};

// O número do corpo sai do objeto. Assim, refazer o mundo de uma foto dá os mesmos números.
[[nodiscard]] JPH::BodyID bodyIdOf(EntityId id);

}  // namespace adam
