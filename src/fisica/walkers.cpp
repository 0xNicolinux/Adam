#include "fisica/walkers.hpp"

#include <Jolt/Core/Reference.h>
#include <Jolt/Core/StreamIn.h>
#include <Jolt/Geometry/Plane.h>
#include <Jolt/Math/Mat44.h>
#include <Jolt/Math/Math.h>
#include <Jolt/Math/MathTypes.h>
#include <Jolt/Math/Quat.h>
#include <Jolt/Math/Real.h>
#include <Jolt/Math/Trigonometry.h>
#include <Jolt/Math/Vec3.h>
#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Body/BodyFilter.h>
#include <Jolt/Physics/Character/CharacterBase.h>
#include <Jolt/Physics/Character/CharacterID.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollisionCollector.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/NarrowPhaseQuery.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/Shape.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/StateRecorder.h>

#include <algorithm>
#include <bit>
#include <cstdint>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "estado/schema.hpp"
#include "estado/world.hpp"
#include "fisica/jolt_world.hpp"
#include "fisica/pairs.hpp"
#include "fisica/rotation.hpp"
#include "fisica/rows.hpp"
#include "fisica/shapes.hpp"

namespace adam {
namespace {

constexpr float stepTime = 1.0F / 60;

JPH::Vec3 across(JPH::Vec3Arg v, JPH::Vec3Arg up) { return v - (up * v.Dot(up)); }

}  // namespace

class Walkers::Walker final : public JPH::CharacterContactListener, JPH::BodyFilter {
 public:
  Walker(JoltWorld& jolt, EntityId id, const BodyRow& body, JPH::Body& real)
      : jolt_(jolt), id_(id), build_(body.build), real_(real) {
    JPH::CharacterVirtualSettings settings;
    settings.mID = JPH::CharacterID(id.slot);
    settings.mShape = real.GetShape();
    settings.mMass = body.build.mass;
    settings.mEnhancedInternalEdgeRemoval = true;  // não tropeça na emenda de dois blocos
    settings.mPenetrationRecoverySpeed = 1;
    inner_ = new JPH::CharacterVirtual(&settings, JPH::RVec3(joltOf(body.pose.at)), quatOf(body.pose.turn),
                                       &jolt.system);
    inner_->SetListener(this);
  }

  void put(const BodyPose& pose, const WalkerRow& how) {
    how_ = how;
    speed_ = joltOf(pose.speed);
    if (vecOf(JPH::Vec3(inner_->GetPosition())) != pose.at) inner_->SetPosition(JPH::RVec3(joltOf(pose.at)));
    if (pose.turn != turn_) inner_->SetRotation(quatOf(pose.turn));
    turn_ = pose.turn;
    inner_->SetMaxStrength(how.push);
    inner_->SetMaxSlopeAngle(JPH::DegreesToRadians(how.slope));
  }

  void step(JPH::Vec3 gravity, const std::vector<Hit>& before) {
    gravity *= how_.fallScale;
    up_ = -gravity.NormalizedOr(-JPH::Vec3::sAxisY());
    standBy();
    inner_->UpdateGroundVelocity();
    touched_.clear();
    const bool stood = floorNow().has_value();
    const bool walks = stood && speed_.Dot(up_) <= 0.01F;
    const JPH::Vec3 ride = stood ? inner_->GetGroundVelocity() : JPH::Vec3::sZero();
    const JPH::RVec3 start = inner_->GetPosition();
    if (!walks || !walk(across(speed_, up_), ride)) {
      inner_->SetPosition(start);
      move((walks ? across(speed_, up_) : speed_) + ride + gravity * stepTime);
    }
    if (build_.flat) {
      JPH::RVec3 at = inner_->GetPosition();
      at.SetZ(start.GetZ());
      inner_->SetPosition(at);
    }
    settle(JPH::Vec3(inner_->GetPosition() - start) / stepTime, ride, stood, walks);
    tell(before);
    jolt_.system.GetBodyInterface().MoveKinematic(real_.GetID(), inner_->GetPosition(), inner_->GetRotation(),
                                                  stepTime);
  }

  [[nodiscard]] BodyPose pose() const {
    return {.at = vecOf(JPH::Vec3(inner_->GetPosition())), .turn = turn_, .speed = vecOf(speed_), .spin = {}};
  }
  [[nodiscard]] Footing footing() const {
    if (!grounded_) return {};
    return {.grounded = true, .normal = vecOf(normal_), .ground = groundOf()};
  }
  [[nodiscard]] EntityId id() const { return id_; }
  // Os pares que ele já toca: a simulação não os conta de novo.
  void addPairs(std::vector<std::uint64_t>& pairs) const {
    for (const EntityId other : touching_) pairs.push_back(PairRules::pair(id_.slot, other.slot));
  }

  void save(JPH::StateRecorder& memory) const {
    inner_->SaveState(memory);
    memory.Write(static_cast<std::uint32_t>(touching_.size()));
    for (const EntityId other : touching_) memory.Write(other);
  }
  void restore(JPH::StateRecorder& memory) {
    inner_->RestoreState(memory);
    std::uint32_t count = 0;
    memory.Read(count);
    touching_.clear();
    const JPH::StreamIn& source = memory;
    for (; count > 0 && !source.IsFailed(); --count) {
      EntityId other;
      memory.Read(other);
      touching_.push_back(other);
    }
  }

  // Que corpos ele nota.
  [[nodiscard]] bool ShouldCollideLocked(const JPH::Body& other) const override {
    return !build_.ghost && !other.IsSensor() && &other != &real_ &&
           jolt_.rules->meet(id_.slot, slotOf(other));
  }
  bool OnContactValidate(const JPH::CharacterVirtual* /*character*/,
                         const JPH::CharacterContact& contact) override {
    const JPH::Body* const other = jolt_.system.GetBodyLockInterfaceNoLock().TryGetBody(contact.mBodyB);
    if (other == nullptr) return false;
    if (!jolt_.rules->of(slotOf(*other)).oneWay) return true;
    return landsOn(*other,
                   {.shape = *inner_->GetShape(),
                    .at = inner_->GetPosition(),
                    .turn = inner_->GetRotation(),
                    .speed = inner_->GetLinearVelocity()},
                   JPH::Vec3(contact.mPosition));
  }

 private:
  // Só o que toca a parte de baixo serve de chão.
  void standBy() {
    const bool round = build_.shape == BodyShape::capsule || build_.shape == BodyShape::sphere;
    foot_ = reachOf(*inner_->GetShape(), inner_->GetRotation(), -up_);
    const float margin = round ? build_.size.x / 2 : foot_ / 2;
    inner_->SetUp(up_);
    inner_->SetSupportingVolume(JPH::Plane(inner_->GetRotation().Conjugated() * up_, foot_ - margin));
  }

  // Vai até onde der, desliza no que encontrar e empurra o que puder.
  void move(JPH::Vec3Arg velocity) {
    asked_ = velocity;
    inner_->SetLinearVelocity(velocity);
    inner_->Update(stepTime, JPH::Vec3::sZero(), {}, {}, *this, {}, jolt_.scratch);
    touch(velocity);
  }

  // Um passo no chão: levanta o corpo na altura de um degrau, anda e pousa. Assim ele sobe degrau e rampa,
  // desce sem voar e não tropeça em emenda. Devolve false se não há onde pousar.
  bool walk(JPH::Vec3Arg flat, JPH::Vec3Arg ride) {
    const JPH::RVec3 start = inner_->GetPosition();
    const JPH::Vec3 carried = across(ride, up_) * stepTime;
    inner_->SetPosition(start + up_ * headroom());
    move(flat + across(ride, up_));
    // Levantado, ele bateu na entrada de um vão baixo em que caberia.
    if (hitsAbove(start + up_ * reachOf(*inner_->GetShape(), inner_->GetRotation(), up_))) {
      inner_->SetPosition(start + up_ * 0.02F);
      move(flat + across(ride, up_));
    }
    // Ele procura o chão onde o chão está agora; depois os dois andam juntos.
    const JPH::Vec3 moved = JPH::Vec3(inner_->GetPosition() - start) - carried;
    inner_->SetPosition(start + moved);
    const float drop =
        std::max(how_.stepUp, across(moved, up_).Length() * JPH::Tan(JPH::DegreesToRadians(how_.slope)));
    if (!inner_->StickToFloor(-up_ * (moved.Dot(up_) + drop + 0.02F), {}, {}, *this, {}, jolt_.scratch) ||
        !floorNow() || isTooHigh(start - up_ * (foot_ - how_.stepUp)))
      return false;
    touch(flat);
    inner_->SetPosition(inner_->GetPosition() + ride * stepTime);
    return true;
  }

  [[nodiscard]] bool hitsAbove(JPH::RVec3Arg head) const {
    return std::ranges::any_of(inner_->GetActiveContacts(), [&](const JPH::CharacterContact& contact) {
      return contact.mHadCollision && JPH::Vec3(contact.mPosition - head).Dot(up_) > 0 &&
             contact.mContactNormal.Dot(asked_) < 0;
    });
  }
  // Ele se apoiou em uma quina acima do degrau que pode subir? A sola redonda escorregaria por ela.
  [[nodiscard]] bool isTooHigh(JPH::RVec3Arg limit) const {
    return std::ranges::any_of(inner_->GetActiveContacts(), [&](const JPH::CharacterContact& contact) {
      if (!contact.mHadCollision || contact.mContactNormal.Dot(up_) < 0.02F) return false;
      if (JPH::Vec3(contact.mPosition - limit).Dot(up_) < 0.02F) return false;
      const auto tread = treadOf(contact);
      return !tread || tread->Dot(contact.mContactNormal) < 0.99F;
    });
  }
  // Para onde olha o que está logo depois da quina em que ele se apoia.
  [[nodiscard]] std::optional<JPH::Vec3> treadOf(const JPH::CharacterContact& contact) const {
    const JPH::Vec3 inward = -across(contact.mContactNormal, up_).NormalizedOr(JPH::Vec3::sZero());
    return groundAt(contact.mPosition + inward * 0.02F + up_ * 0.05F, 0.1F);
  }

  // Quanto ele pode se levantar, até a altura de um degrau, sem bater a cabeça.
  [[nodiscard]] float headroom() const {
    const JPH::Mat44 at = JPH::Mat44::sRotationTranslation(inner_->GetRotation(), inner_->GetPosition()) *
                          JPH::Mat44::sTranslation(inner_->GetShape()->GetCenterOfMass());
    const JPH::RShapeCast cast(inner_->GetShape(), JPH::Vec3::sOne(), at, up_ * (how_.stepUp + 0.02F));
    JPH::AllHitCollisionCollector<JPH::CastShapeCollector> found;
    jolt_.system.GetNarrowPhaseQuery().CastShape(cast, {}, JPH::RVec3::sZero(), found, {}, {}, *this);
    float free = 1;
    for (const JPH::ShapeCastResult& hit : found.mHits) {
      const JPH::Body* const body = jolt_.system.GetBodyLockInterfaceNoLock().TryGetBody(hit.mBodyID2);
      const bool above = hit.mPenetrationAxis.NormalizedOr(JPH::Vec3::sZero()).Dot(up_) > 0.1F;
      if (above && body != nullptr && !jolt_.rules->of(slotOf(*body)).oneWay)
        free = std::min(free, hit.mFraction);
    }
    return std::max((free * (how_.stepUp + 0.02F)) - 0.02F, 0.0F);
  }

  // A velocidade que sobrou do passo. No chão, ela é em relação a ele.
  void settle(JPH::Vec3 went, JPH::Vec3Arg ride, bool stood, bool walks) {
    const std::optional<JPH::Vec3> floor = floorNow();
    grounded_ = floor && (walks || speed_.Dot(up_) <= 0.01F);
    if (floor) normal_ = groundAt(inner_->GetPosition(), foot_ + how_.stepUp).value_or(*floor);
    JPH::Vec3 asked = asked_;
    if (grounded_) {
      const JPH::Vec3 base = across(stood ? ride : inner_->GetGroundVelocity(), up_);
      // Quem cai parado em uma plataforma segue com ela.
      asked = !stood && across(asked, up_).Length() < 0.01F ? JPH::Vec3::sZero() : across(asked, up_) - base;
      went = across(went, up_) - base;
    }
    // Cair em uma rampa, ou ser empurrado, não dá embalo a ninguém.
    if (went.LengthSq() > asked.LengthSq()) went = went.NormalizedOr(JPH::Vec3::sZero()) * asked.Length();
    if (const float extra = went.Dot(up_) - std::max(asked.Dot(up_), 0.0F); extra > 0) went -= up_ * extra;
    // Se nada o deteve, fica a velocidade pedida, sem o arredondamento da posição.
    speed_ = (went - asked).Length() < 0.02F ? asked : went;
  }

  // Para onde olha o chão em que ele está de pé.
  [[nodiscard]] std::optional<JPH::Vec3> floorNow() const {
    using enum JPH::CharacterBase::EGroundState;
    if (inner_->GetGroundState() == OnGround) return inner_->GetGroundNormal();
    if (inner_->GetGroundState() != OnSteepGround) return std::nullopt;
    // Meio pé na quina de um degrau ainda é chão, se ele não estiver pendurado: com outro logo abaixo dele.
    if (!groundAt(inner_->GetPosition(), foot_ + how_.stepUp)) return std::nullopt;
    for (const JPH::CharacterContact& contact : inner_->GetActiveContacts()) {
      if (!contact.mHadCollision || contact.mContactNormal.Dot(up_) < 0.02F) continue;
      if (const auto tread = treadOf(contact)) return tread;
    }
    return std::nullopt;
  }
  // Para onde olha o que há logo abaixo deste ponto, se der para pisar.
  [[nodiscard]] std::optional<JPH::Vec3> groundAt(JPH::RVec3Arg from, float depth) const {
    const JPH::RRayCast ray{from, -up_ * depth};
    JPH::RayCastResult found;
    if (!jolt_.system.GetNarrowPhaseQuery().CastRay(ray, found, {}, {}, *this) || found.mFraction <= 0)
      return std::nullopt;
    const JPH::Body* const body = jolt_.system.GetBodyLockInterfaceNoLock().TryGetBody(found.mBodyID);
    if (body == nullptr) return std::nullopt;
    const JPH::Vec3 normal =
        body->GetWorldSpaceSurfaceNormal(found.mSubShapeID2, ray.GetPointOnRay(found.mFraction));
    return normal.Dot(up_) >= inner_->GetCosMaxSlopeAngle() ? std::optional(normal) : std::nullopt;
  }

  [[nodiscard]] static EntityId entityOf(std::uint64_t data) { return std::bit_cast<EntityId>(data); }
  [[nodiscard]] EntityId groundOf() const {
    const JPH::Body* const body =
        jolt_.system.GetBodyLockInterfaceNoLock().TryGetBody(inner_->GetGroundBodyID());
    return body != nullptr ? entityOf(body->GetUserData()) : EntityId{};
  }

  // Anota quem ele toca agora.
  void touch(JPH::Vec3Arg velocity) {
    for (const JPH::CharacterContact& contact : inner_->GetActiveContacts()) {
      if (!contact.mHadCollision || contact.mWasDiscarded || contact.mBodyB.IsInvalid()) continue;
      const EntityId other = entityOf(contact.mUserData);
      if (std::ranges::contains(touched_, other, &Hit::second)) continue;
      const float impact = -(velocity - contact.mLinearVelocity).Dot(contact.mContactNormal);
      touched_.push_back({.first = id_,
                          .second = other,
                          .at = vecOf(JPH::Vec3(contact.mPosition)),
                          .impact = std::max(impact, 0.0F)});
    }
  }
  // Conta os toques novos. before são os do passo anterior: quem bateu nele já foi contado.
  void tell(const std::vector<Hit>& before) {
    std::vector<EntityId> now;
    for (const Hit& touch : touched_) {
      now.push_back(touch.second);
      const auto told = [&](const Hit& hit) {
        return (hit.first == id_ && hit.second == touch.second) ||
               (hit.first == touch.second && hit.second == id_);
      };
      if (!std::ranges::contains(touching_, touch.second) && !std::ranges::any_of(before, told))
        jolt_.hits.add(touch);
    }
    std::ranges::sort(now, {}, &EntityId::slot);
    touching_ = std::move(now);
  }

  JoltWorld& jolt_;
  EntityId id_;
  BodyBuild build_;
  JPH::Body& real_;
  JPH::Ref<JPH::CharacterVirtual> inner_;
  WalkerRow how_;
  JPH::Vec3 speed_ = JPH::Vec3::sZero();  // a das colunas
  Vec3 turn_;
  bool grounded_ = false;
  JPH::Vec3 normal_ = JPH::Vec3::sAxisY();  // a do chão
  // Só durante o passo.
  JPH::Vec3 up_ = JPH::Vec3::sAxisY();
  JPH::Vec3 asked_ = JPH::Vec3::sZero();  // a velocidade do último movimento
  float foot_ = 0;                        // do meio do corpo até a sola
  std::vector<Hit> touched_;
  std::vector<EntityId> touching_;
};

Walkers::Walkers(JoltWorld& jolt, const Columns& rows) : jolt_(jolt), rows_(rows) {}
Walkers::~Walkers() = default;

void Walkers::put(EntityId id, const BodyRow& body, const WalkerRow& how, JPH::Body& real, bool fresh) {
  std::unique_ptr<Walker>& walker = all_[id.slot];
  if (!walker || fresh) walker = std::make_unique<Walker>(jolt_, id, body, real);
  walker->put(body.pose, how);
}

void Walkers::drop(std::uint32_t slot) { all_.erase(slot); }

void Walkers::step(const World& world, Vec3 gravity) {
  std::vector<std::uint64_t> known;
  for (const auto& [slot, walker] : all_) {
    walker->step(joltOf(gravity), world.hits());
    walker->addPairs(known);
  }
  jolt_.hits.mute(std::move(known));
}

void Walkers::writeBack(World& world, EntityId id, BodyPose& pose) const {
  const Walker& walker = *all_.at(id.slot);
  pose = walker.pose();
  rows_.writeFooting(world, id, walker.footing());
}

void Walkers::save(JPH::StateRecorder& memory) const {
  for (const auto& [slot, walker] : all_) walker->save(memory);
}
void Walkers::restore(JPH::StateRecorder& memory) {
  for (const auto& [slot, walker] : all_) walker->restore(memory);
}

}  // namespace adam
