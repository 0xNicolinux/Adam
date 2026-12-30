#include "fisica/search.hpp"

#include <Jolt/Math/Real.h>
#include <Jolt/Math/Vec3.h>
#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Body/BodyFilter.h>
#include <Jolt/Physics/Body/BodyID.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/CollisionCollector.h>
#include <Jolt/Physics/Collision/NarrowPhaseQuery.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/Shape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/ShapeCast.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <expected>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

#include "base/error.hpp"
#include "estado/probe.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"
#include "fisica/jolt_world.hpp"
#include "fisica/pairs.hpp"
#include "fisica/rotation.hpp"

namespace adam {
namespace {

class ChoiceFilter final : public JPH::BodyFilter {
 public:
  ChoiceFilter(const JoltWorld& jolt, const Choice& choice, std::uint64_t groups)
      : rules_(*jolt.rules), skip_(choice.skip), groups_(groups), ghosts_(choice.ghosts) {}

  [[nodiscard]] bool ShouldCollideLocked(const JPH::Body& body) const override {
    if (body.IsSensor() && !ghosts_) return false;
    if (std::bit_cast<EntityId>(body.GetUserData()) == skip_) return false;
    return groups_ == 0 || (rules_.of(slotOf(body)).groups & groups_) != 0;
  }

 private:
  const PairRules& rules_;
  EntityId skip_;
  std::uint64_t groups_;
  bool ghosts_;
};

Result<std::uint64_t> groupsOf(const JoltWorld& jolt, const Choice& choice) {
  const auto groups = jolt.rules->bitsOf(choice.groups);
  if (!groups) return std::unexpected(Error{"física: grupos demais; o máximo é 64 nomes"});
  return *groups;
}

// O que foi tocado, antes de virar resposta. O número do corpo desempata, para a ordem ser sempre a mesma.
struct Touch {
  JPH::BodyID body;
  float part = 0;  // de 0, em from, a 1, em to
  Vec3 at, normal;
  JPH::SubShapeID side;

  [[nodiscard]] std::pair<float, std::uint32_t> order() const { return {part, body.GetIndex()}; }
};

// Guarda o melhor toque de cada corpo, ou só o melhor de todos.
template <class Base>
class Gather final : public Base {
 public:
  using Reading = Touch (*)(const typename Base::ResultType& result);
  Gather(bool onlyFirst, Reading reading) : onlyFirst_(onlyFirst), reading_(reading) {}

  void AddHit(const typename Base::ResultType& result) override {
    const Touch touch = reading_(result);
    const auto known = onlyFirst_ ? touches.begin() : std::ranges::find(touches, touch.body, &Touch::body);
    if (known == touches.end()) {
      touches.push_back(touch);
    } else if (touch.order() < known->order()) {
      *known = touch;
    }
    // Um pouco além: outro corpo à mesma distância ainda conta, para o desempate.
    if (onlyFirst_ && touch.part > 0) {
      this->UpdateEarlyOutFraction(std::min(this->GetEarlyOutFraction(),
                                            std::nextafter(touch.part, std::numeric_limits<float>::max())));
    }
  }

  std::vector<Touch> touches;

 private:
  bool onlyFirst_;
  Reading reading_;
};

std::vector<Touch> castRay(const JoltWorld& jolt, const Path& path, const JPH::BodyFilter& filter,
                           bool onlyFirst) {
  const JPH::RRayCast ray(JPH::RVec3(joltOf(path.from)), joltOf(path.to - path.from));
  Gather<JPH::CastRayCollector> found(onlyFirst, [](const JPH::RayCastResult& result) {
    return Touch{.body = result.mBodyID, .part = result.mFraction, .side = result.mSubShapeID2};
  });
  jolt.system.GetNarrowPhaseQuery().CastRay(ray, {}, found, {}, {}, filter);
  for (Touch& touch : found.touches) {
    const JPH::RVec3 at = ray.GetPointOnRay(touch.part);
    const JPH::Body* const body = jolt.system.GetBodyLockInterfaceNoLock().TryGetBody(touch.body);
    touch.at = vecOf(JPH::Vec3(at));
    // Quem já nasce dentro de um corpo não toca lado nenhum: o normal aponta de volta.
    touch.normal = touch.part > 0 && body != nullptr ? vecOf(body->GetWorldSpaceSurfaceNormal(touch.side, at))
                                                     : normalized(path.from - path.to);
  }
  return std::move(found.touches);
}

std::vector<Touch> castBall(const JoltWorld& jolt, const Path& path, const JPH::BodyFilter& filter,
                            bool onlyFirst) {
  const JPH::SphereShape ball(path.radius);
  ball.SetEmbedded();
  const JPH::RVec3 from(joltOf(path.from));
  const JPH::RShapeCast cast(&ball, JPH::Vec3::sReplicate(1), JPH::RMat44::sTranslation(from),
                             joltOf(path.to - path.from));
  Gather<JPH::CastShapeCollector> found(onlyFirst, [](const JPH::ShapeCastResult& result) {
    return Touch{.body = result.mBodyID2,
                 .part = result.mFraction,
                 .at = vecOf(result.mContactPointOn2),
                 .normal = vecOf(-result.mPenetrationAxis.NormalizedOr(JPH::Vec3::sZero()))};
  });
  jolt.system.GetNarrowPhaseQuery().CastShape(cast, {}, from, found, {}, {}, filter);
  for (Touch& touch : found.touches) touch.at = touch.at + path.from;
  return std::move(found.touches);
}

EntityId entityOf(const JoltWorld& jolt, JPH::BodyID id) {
  const JPH::Body* const body = jolt.system.GetBodyLockInterfaceNoLock().TryGetBody(id);
  return body != nullptr ? std::bit_cast<EntityId>(body->GetUserData()) : EntityId{};
}

}  // namespace

Result<std::vector<Finding>> searchAlong(const JoltWorld& jolt, const Path& path, bool onlyFirst) {
  const float whole = length(path.to - path.from);
  if (!(whole > 0)) return {};
  const auto groups = groupsOf(jolt, path.choice);
  if (!groups) return std::unexpected(groups.error());
  const ChoiceFilter filter(jolt, path.choice, *groups);
  std::vector<Touch> touches =
      path.radius > 0 ? castBall(jolt, path, filter, onlyFirst) : castRay(jolt, path, filter, onlyFirst);
  std::ranges::sort(touches, {}, &Touch::order);
  std::vector<Finding> out;
  out.reserve(touches.size());
  for (const Touch& touch : touches) {
    out.push_back({.entity = entityOf(jolt, touch.body),
                   .at = touch.at,
                   .normal = touch.normal,
                   .distance = touch.part * whole});
  }
  return out;
}

Result<std::vector<EntityId>> searchInside(const JoltWorld& jolt, const Zone& zone) {
  const auto groups = groupsOf(jolt, zone.choice);
  if (!groups) return std::unexpected(groups.error());
  const ChoiceFilter filter(jolt, zone.choice, *groups);
  const JPH::ShapeRefC shape = zone.radius > 0 ? JPH::ShapeRefC(new JPH::SphereShape(zone.radius))
                                               : JPH::ShapeRefC(new JPH::BoxShape(joltOf(zone.size) / 2, 0));
  class Bodies final : public JPH::CollideShapeCollector {
   public:
    void AddHit(const JPH::CollideShapeResult& result) override { ids.push_back(result.mBodyID2); }
    std::vector<JPH::BodyID> ids;
  } found;
  const JPH::RVec3 at(joltOf(zone.at));
  jolt.system.GetNarrowPhaseQuery().CollideShape(shape, JPH::Vec3::sReplicate(1),
                                                 JPH::RMat44::sRotationTranslation(quatOf(zone.turn), at), {},
                                                 at, found, {}, {}, filter);
  std::vector<EntityId> out;
  out.reserve(found.ids.size());
  for (const JPH::BodyID id : found.ids) out.push_back(entityOf(jolt, id));
  std::ranges::sort(out, {}, &EntityId::slot);
  const auto repeated = std::ranges::unique(out);
  out.erase(repeated.begin(), repeated.end());
  return out;
}

}  // namespace adam
