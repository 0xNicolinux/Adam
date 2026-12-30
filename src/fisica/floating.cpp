#include "fisica/floating.hpp"

#include <Jolt/Geometry/AABox.h>
#include <Jolt/Math/MathTypes.h>
#include <Jolt/Math/Quat.h>
#include <Jolt/Math/Real.h>
#include <Jolt/Math/Vec3.h>
#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Collision/Shape/Shape.h>

#include <algorithm>
#include <cmath>
#include <expected>
#include <format>
#include <optional>
#include <stdexcept>
#include <string_view>

#include "base/error.hpp"
#include "estado/pool.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"
#include "estado/waters.hpp"
#include "estado/wave.hpp"
#include "estado/world.hpp"
#include "fisica/jolt_world.hpp"
#include "fisica/rotation.hpp"
#include "fisica/volumes.hpp"
#include "fisica/wakes.hpp"

namespace adam {
namespace {

constexpr float stepTime = 1.0F / 60;

// O que se sabe do corpo antes de olhar a água.
struct Floater {
  float lift = 0;     // a aceleração para fora d'água, com ele todo dentro
  float drag = 0;     // quanto a água o segura
  float gravity = 0;  // para calcular o balanço
};

float along(JPH::Vec3Arg half, JPH::QuatArg turn, JPH::Vec3Arg way) {
  const JPH::Vec3 local = (turn.Conjugated() * way).Abs();
  return local.Dot(half);
}

// A força de uma parte do corpo, por quilo. tall é a altura dela, e wide, o tamanho do corpo inteiro.
JPH::Vec3 pushOn(const Floater& body, const WaterPoint& water, JPH::Vec3Arg speed, float wet, float tall,
                 float wide) {
  const JPH::Vec3 out = joltOf(water.normal);
  const JPH::Vec3 slip = speed - joltOf(water.speed);
  const float rise = slip.Dot(out);
  const JPH::Vec3 slide = slip - (out * rise);
  // Subir e descer empurra muita água; deslizar, pouca. As duas crescem com a velocidade.
  const float heave = body.drag * ((0.9F * std::sqrt(body.gravity / tall)) + (0.5F * std::abs(rise) / tall));
  const float glide = body.drag * (0.35F + (0.35F * slide.Length() / wide));
  constexpr float most = 0.5F / stepTime;  // mais que isto, a água o jogaria para o outro lado
  return ((out * body.lift) - (out * (rise * std::min(heave, most))) - (slide * std::min(glide, most))) * wet;
}

// Como a água encontrou o corpo.
struct Soaked {
  float wet = 0;                     // quanto dele está nela, de 0 a 1
  std::optional<WaterPoint> center;  // a água no meio dele
  Vec3 middle;
  float wide = 0;
};

// O volume da calota de uma bola, com o meio a essa fundura.
float capOf(float depth, float radius) {
  const float t = std::clamp((depth / (2 * radius)) + 0.5F, 0.0F, 1.0F);
  return t * t * (3 - (2 * t));
}

void floatBall(JPH::BodyInterface& bodies, const JPH::Body& body, const Floater& floater, float radius,
               Soaked& out) {
  if (!out.center) return;
  out.wet = capOf(static_cast<float>(out.center->depth), radius);
  if (!body.IsDynamic() || out.wet <= 0) return;
  const float mass = 1 / body.GetMotionProperties()->GetInverseMass();
  const JPH::Vec3 push =
      pushOn(floater, *out.center, body.GetLinearVelocity(), out.wet, 2 * radius, out.wide);
  bodies.AddForce(body.GetID(), push * mass);
  // Uma força no meio não freia o giro.
  const float spun = 0.4F * mass * radius * radius * 1.2F * floater.drag * out.wet;
  bodies.AddTorque(body.GetID(), body.GetAngularVelocity() * -spun);
}

// Empurra o corpo, parte por parte.
Soaked floatBody(JPH::BodyInterface& bodies, const JPH::Body& body, const Waters& waters,
                 const Floater& floater, Volumes& volumes) {
  const JPH::AABox box = body.GetShape()->GetLocalBounds();
  const JPH::Vec3 half = box.GetExtent();
  const JPH::Quat turn = body.GetRotation();
  const JPH::RVec3 middle = body.GetCenterOfMassPosition() + turn * box.GetCenter();
  std::optional<double> hint;
  Soaked out{.wet = 0,
             .center = waters.at(vecOf(JPH::Vec3(middle)), &hint),
             .middle = vecOf(JPH::Vec3(middle)),
             .wide = std::max(half.ReduceMax() * 2, 0.02F)};
  if (half.Length() > 1) hint.reset();  // as pontas de um corpo grande ficam longe do meio dele
  if (body.GetShape()->GetSubType() == JPH::EShapeSubType::Sphere) {
    floatBall(bodies, body, floater, half.GetX(), out);
    return out;
  }
  const bool pushed = body.IsDynamic();
  const float mass = pushed ? 1 / body.GetMotionProperties()->GetInverseMass() : 0;
  for (const Volume::Part& part : volumes.of(*body.GetShape()).parts) {
    if (part.share <= 0) continue;
    const JPH::RVec3 at = body.GetCenterOfMassPosition() + turn * part.at;
    std::optional<double> near = hint;
    const auto water = waters.at(vecOf(JPH::Vec3(at)), &near);
    if (!water) continue;
    const float tall = std::max(2 * along(part.half, turn, joltOf(water->normal)), 0.01F);
    const float wet = std::clamp((static_cast<float>(water->depth) / tall) + 0.5F, 0.0F, 1.0F) * part.share;
    out.wet += wet;
    if (!pushed || wet <= 0) continue;
    const JPH::Vec3 push = pushOn(floater, *water, body.GetPointVelocity(at), wet, tall, out.wide);
    bodies.AddForce(body.GetID(), push * mass, at);
  }
  return out;
}

// Quanto da água o corpo mexe: só quem a toca sem estar todo nela.
std::optional<Wakes::Stir> stirOf(EntityId id, const JPH::Body& body, const Soaked& soaked) {
  if (!soaked.center || !soaked.center->still || soaked.wet <= 0.02F || soaked.wet >= 0.98F) return {};
  const JPH::Vec3 out = joltOf(soaked.center->normal);
  const JPH::Vec3 slip = body.GetLinearVelocity() - joltOf(soaked.center->speed);
  const float rise = slip.Dot(out);
  return Wakes::Stir{.by = id,
                     .at = soaked.middle + (soaked.center->normal * static_cast<float>(soaked.center->depth)),
                     .rise = rise,
                     .slide = (slip - (out * rise)).Length(),
                     .wide = soaked.wide};
}

}  // namespace

Floating::Floating(JoltWorld& jolt, const Schema& schema) : jolt_(jolt), wakes_(schema) {
  const auto component = schema.component("buoy");
  const auto field = [&](std::string_view name) {
    const auto found = schema.field(name);
    if (!found) throw std::logic_error("faltam os componentes de quem boia");
    return *found;
  };
  if (!component) throw std::logic_error("faltam os componentes de quem boia");
  mask_ = schema.withNeeds(*component);
  rest_ = field("buoyRest");
  drag_ = field("buoyDrag");
  leak_ = field("buoyLeak");
  full_ = field("buoyFull");
  wet_ = field("buoyWet");
}

Result<void> Floating::step(World& world, const WaveShape* shape, Vec3 gravity) {
  wakes_.settle(world);
  volumes_.tidy();
  world.each(mask_, found_);
  if (found_.empty()) return {};
  const auto waters = Waters::read(world, shape);
  if (!waters) return std::unexpected(waters.error());
  const float pull = joltOf(gravity).Length();
  JPH::BodyInterface& bodies = jolt_.system.GetBodyInterface();
  for (const EntityId id : found_) {
    const auto rest = static_cast<float>(world.read<double>(id, rest_));
    const auto drag = static_cast<float>(world.read<double>(id, drag_));
    if (!(rest >= 0.02F && rest <= 1000)) {
      return std::unexpected(
          Error{std::format("objeto {}: buoyRest vai de 0,02, uma bolha, a 1000", id.slot)});
    }
    if (!(drag >= 0 && drag <= 100)) {
      return std::unexpected(Error{std::format("objeto {}: buoyDrag vai de 0 a 100", id.slot)});
    }
    const JPH::Body* const body = jolt_.system.GetBodyLockInterfaceNoLock().TryGetBody(bodyIdOf(id));
    if (body == nullptr) continue;
    const double leak = world.read<double>(id, leak_);
    const double full = world.read<double>(id, full_);
    if (!(leak >= 0 && leak <= 100 && full >= 0 && full <= 1)) {
      return std::unexpected(
          Error{std::format("objeto {}: buoyLeak vai de 0 a 100, e buoyFull, de 0 a 1", id.slot)});
    }
    // A água que entrou pesa: cheio, nem a cortiça boia.
    const float heavy = rest + static_cast<float>(full);
    const Floater floater{.lift = pull / heavy, .drag = drag, .gravity = pull};
    const Soaked soaked = waters->empty() ? Soaked{} : floatBody(bodies, *body, *waters, floater, volumes_);
    world.write(id, wet_, static_cast<double>(soaked.wet));
    if (leak > 0) {
      const double flows = (soaked.wet > 0 ? static_cast<double>(soaked.wet) : -1.0) * leak * stepTime;
      world.write(id, full_, std::clamp(full + flows, 0.0, 1.0));
    }
    if (const auto stir = stirOf(id, *body, soaked)) wakes_.stir(world, *stir);
  }
  return {};
}

}  // namespace adam
