#include "fisica/jolt_world.hpp"

#include <Jolt/Core/Core.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/IssueReporting.h>
#include <Jolt/Core/JobSystem.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Core/Memory.h>
#include <Jolt/Math/Real.h>
#include <Jolt/Math/Vec3.h>
#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Body/BodyID.h>
#include <Jolt/Physics/Collision/CollisionGroup.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/RegisterTypes.h>

#include <algorithm>
#include <bit>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <mutex>
#include <tuple>
#include <utility>
#include <vector>

#include "estado/schema.hpp"
#include "estado/world.hpp"
#include "fisica/rotation.hpp"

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

unsigned registered(unsigned threads) {
  registerJolt();
  return threads;
}

std::unique_ptr<JPH::JobSystem> makeJobs(unsigned threads) {
  if (threads <= 1) return std::make_unique<JPH::JobSystemSingleThreaded>(JPH::cMaxPhysicsJobs);
  return std::make_unique<JPH::JobSystemThreadPool>(JPH::cMaxPhysicsJobs, JPH::cMaxPhysicsBarriers,
                                                    static_cast<int>(threads) - 1);
}

}  // namespace

void JointFilter::assign(std::vector<std::uint64_t> pairs) {
  pairs_ = std::move(pairs);
  std::ranges::sort(pairs_);
}

std::uint64_t JointFilter::pair(std::uint32_t a, std::uint32_t b) {
  return (static_cast<std::uint64_t>(std::min(a, b)) << 32U) | std::max(a, b);
}

bool JointFilter::CanCollide(const JPH::CollisionGroup& a, const JPH::CollisionGroup& b) const {
  return pairs_.empty() || !std::ranges::binary_search(pairs_, pair(a.GetGroupID(), b.GetGroupID()));
}

void HitCollector::OnContactAdded(const JPH::Body& a, const JPH::Body& b,
                                  const JPH::ContactManifold& manifold, JPH::ContactSettings& /*settings*/) {
  const JPH::RVec3 at = manifold.GetWorldSpaceContactPointOn1(0);
  const JPH::Vec3 approach = a.GetPointVelocity(at) - b.GetPointVelocity(at);
  Hit hit{.first = std::bit_cast<EntityId>(a.GetUserData()),
          .second = std::bit_cast<EntityId>(b.GetUserData()),
          .at = vecOf(JPH::Vec3(at)),
          .impact = std::max(0.0F, approach.Dot(manifold.mWorldSpaceNormal))};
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
    : scratch(registered(threads) > 0 ? 16U * 1024 * 1024 : 0),
      jobs(makeJobs(threads)),
      joints(new JointFilter) {
  system.Init(maxBodies, 0, maxPairs, maxContacts, layers, layerFilter, pairFilter);
  system.SetContactListener(&hits);
}

JPH::BodyID bodyIdOf(EntityId id) {
  return JPH::BodyID(id.slot, static_cast<JPH::uint8>((id.generation / 2) & JPH::BodyID::cMaxSequenceNumber));
}

}  // namespace adam
