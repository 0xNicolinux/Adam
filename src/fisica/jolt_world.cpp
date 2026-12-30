#include "fisica/jolt_world.hpp"

#include <Jolt/Core/Core.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/IssueReporting.h>
#include <Jolt/Core/JobSystem.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Core/Memory.h>
#include <Jolt/Math/MathTypes.h>
#include <Jolt/Math/Real.h>
#include <Jolt/Math/Vec3.h>
#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Body/BodyID.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/RegisterTypes.h>

#include <algorithm>
#include <bit>
#include <cstdint>
#include <memory>
#include <mutex>
#include <tuple>
#include <utility>
#include <vector>

#include "estado/schema.hpp"
#include "estado/world.hpp"
#include "fisica/pairs.hpp"
#include "fisica/rotation.hpp"

#ifdef JPH_ENABLE_ASSERTS
#include <cstdio>
#endif

namespace adam {
namespace {

#ifdef JPH_ENABLE_ASSERTS
// Devolver true para o programa ali mesmo, com a pilha de chamadas para o depurador.
bool assertFailed(const char* what, const char* message, const char* file, JPH::uint line) {
  std::fprintf(stderr, "Jolt: %s:%u: %s %s\n", file, line, what, message == nullptr ? "" : message);
  return true;
}
#endif

// O Jolt guarda os tipos dele em um lugar só, para o programa inteiro.
void registerJolt() {
  static const bool once = [] {
    JPH::RegisterDefaultAllocator();
    JPH_IF_ENABLE_ASSERTS(JPH::AssertFailed = assertFailed;)
    JPH::Factory::sInstance = new JPH::Factory();
    JPH::RegisterTypes();
    return true;
  }();
  (void)once;
}

std::unique_ptr<JPH::JobSystem> makeJobs(unsigned threads) {
  if (threads <= 1) return std::make_unique<JPH::JobSystemSingleThreaded>(JPH::cMaxPhysicsJobs);
  // Uma tarefa que a thread principal adiantou só deixa a fila quando outra thread passa por ela. Correndo
  // sem janela, em um computador cheio, dezenas de passos se juntam ali antes de alguma acordar.
  constexpr JPH::uint slots = JPH::cMaxPhysicsJobs * 8;
  return std::make_unique<JPH::JobSystemThreadPool>(slots, JPH::cMaxPhysicsBarriers,
                                                    static_cast<int>(threads) - 1);
}

}  // namespace

JPH::ValidateResult HitCollector::OnContactValidate(const JPH::Body& a, const JPH::Body& b,
                                                    JPH::RVec3Arg base,
                                                    const JPH::CollideShapeResult& result) {
  const auto isLedge = [&](const JPH::Body& ledge, const JPH::Body& other) {
    return rules_->of(slotOf(ledge)).oneWay && !ledge.IsSensor() && !other.IsSensor();
  };
  const auto lands = [&](const JPH::Body& ledge, const JPH::Body& other, JPH::Vec3Arg touch) {
    return landsOn(ledge,
                   {.shape = *other.GetShape(),
                    .at = other.GetPosition(),
                    .turn = other.GetRotation(),
                    .speed = other.GetLinearVelocity(),
                    .held = system_->WereBodiesInContact(ledge.GetID(), other.GetID())},
                   JPH::Vec3(base) + touch);
  };
  const bool ledgeA = isLedge(a, b);
  const bool ledgeB = isLedge(b, a);
  if (!ledgeA && !ledgeB) return JPH::ValidateResult::AcceptAllContactsForThisBodyPair;
  const bool holds =
      (!ledgeA || lands(a, b, result.mContactPointOn1)) && (!ledgeB || lands(b, a, result.mContactPointOn2));
  return holds ? JPH::ValidateResult::AcceptContact : JPH::ValidateResult::RejectContact;
}

void HitCollector::OnContactAdded(const JPH::Body& a, const JPH::Body& b,
                                  const JPH::ContactManifold& manifold, JPH::ContactSettings& /*settings*/) {
  if (std::ranges::binary_search(muted_, PairRules::pair(slotOf(a), slotOf(b)))) return;
  const JPH::RVec3 at = manifold.GetWorldSpaceContactPointOn1(0);
  const JPH::Vec3 approach = a.GetPointVelocity(at) - b.GetPointVelocity(at);
  const Hit hit{.first = std::bit_cast<EntityId>(a.GetUserData()),
                .second = std::bit_cast<EntityId>(b.GetUserData()),
                .at = vecOf(JPH::Vec3(at)),
                .impact = std::max(0.0F, approach.Dot(manifold.mWorldSpaceNormal))};
  add(hit);
}

void HitCollector::mute(std::vector<std::uint64_t> pairs) {
  muted_ = std::move(pairs);
  std::ranges::sort(muted_);
}

void HitCollector::add(Hit hit) {
  if (hit.first.slot > hit.second.slot) std::swap(hit.first, hit.second);
  const std::scoped_lock lock(mutex_);
  hits_.push_back(hit);
}

void HitCollector::take(std::vector<Hit>& out) {
  const auto key = [](const Hit& h) {
    return std::tuple(h.first.slot, h.second.slot, h.at.x, h.at.y, h.at.z, h.impact);
  };
  std::ranges::sort(hits_, {}, key);
  out.swap(hits_);
  hits_.clear();
}

JoltWorld::JoltWorld(unsigned threads)
    : rules((registerJolt(), new PairRules)),
      hits(*rules, system),
      scratch(16U * 1024 * 1024),
      jobs(makeJobs(threads)) {
  system.Init(maxBodies, 0, maxPairs, maxContacts, layers, layerFilter, pairFilter);
  system.SetContactListener(&hits);
}

JPH::BodyID bodyIdOf(EntityId id) {
  return JPH::BodyID(id.slot, static_cast<JPH::uint8>((id.generation / 2) & JPH::BodyID::cMaxSequenceNumber));
}

}  // namespace adam
