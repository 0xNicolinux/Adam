#include "fisica/build.hpp"

#include <Jolt/Core/Reference.h>
#include <Jolt/Math/Mat44.h>
#include <Jolt/Math/Quat.h>
#include <Jolt/Math/Real.h>
#include <Jolt/Math/Vec3.h>
#include <Jolt/Physics/Body/AllowedDOFs.h>
#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/MotionQuality.h>
#include <Jolt/Physics/Body/MotionType.h>
#include <Jolt/Physics/Collision/Shape/Shape.h>
#include <Jolt/Physics/Constraints/Constraint.h>
#include <Jolt/Physics/Constraints/DistanceConstraint.h>
#include <Jolt/Physics/Constraints/FixedConstraint.h>
#include <Jolt/Physics/Constraints/HingeConstraint.h>
#include <Jolt/Physics/Constraints/MotorSettings.h>
#include <Jolt/Physics/Constraints/PointConstraint.h>
#include <Jolt/Physics/Constraints/SliderConstraint.h>
#include <Jolt/Physics/Constraints/SwingTwistConstraint.h>
#include <Jolt/Physics/Constraints/TwoBodyConstraint.h>

#include <cmath>
#include <cstdint>

#include "estado/schema.hpp"
#include "fisica/jolt_world.hpp"
#include "fisica/rotation.hpp"
#include "fisica/rows.hpp"

namespace adam {
namespace {

JPH::EMotionType motionOf(BodyKind kind) {
  switch (kind) {
    case BodyKind::fixed:
      return JPH::EMotionType::Static;
    case BodyKind::moved:
      return JPH::EMotionType::Kinematic;
    case BodyKind::dynamic:
      break;
  }
  return JPH::EMotionType::Dynamic;
}

struct Pins {
  JPH::RVec3 from, to;
  JPH::Vec3 fromAxis, toAxis, fromSide, toSide;  // cada lado, atravessado no eixo
  std::uint32_t priority = 0;
};

// A direção de onde se mede o giro, bem atravessada no eixo.
JPH::Vec3 sideOf(Vec3 side, JPH::Vec3 axis) {
  if (side == Vec3{}) return axis.GetNormalizedPerpendicular();
  const JPH::Vec3 asked = joltOf(side);
  return (asked - axis * asked.Dot(axis)).Normalized();
}

// Um corpo do plano 2D só gira em z; um parado não gira.
bool onlyTurnsInPlane(const JPH::Body& body) {
  return !body.IsDynamic() || body.GetMotionProperties()->GetAllowedDOFs() == JPH::EAllowedDOFs::Plane2D;
}

// No plano 2D, um dos dois lados de um cone podia ficar atravessado em z, onde nada gira, e o Jolt desligava
// o motor inteiro. Virar os dois lados juntos não muda os limites, porque o cone é redondo.
void turnSides(Pins& pins) {
  constexpr float aslant = 0.7F;
  pins.fromSide = JPH::Quat::sRotation(pins.fromAxis, aslant) * pins.fromSide;
  pins.toSide = JPH::Quat::sRotation(pins.toAxis, aslant) * pins.toSide;
}

// O que toda junta tem. Os pinos valem no espaço de cada corpo.
template <class Settings>
void place(Settings& settings, const Pins& pins) {
  settings.mConstraintPriority = pins.priority;
  settings.mSpace = JPH::EConstraintSpace::LocalToBodyCOM;
}

JPH::HingeConstraintSettings hinge(const JointBuild& build, const Pins& pins) {
  JPH::HingeConstraintSettings settings;
  place(settings, pins);
  settings.mPoint1 = pins.from;
  settings.mPoint2 = pins.to;
  settings.mHingeAxis1 = pins.fromAxis;
  settings.mHingeAxis2 = pins.toAxis;
  settings.mNormalAxis1 = pins.fromSide;
  settings.mNormalAxis2 = pins.toSide;
  settings.mLimitsMin = -build.swing;
  settings.mLimitsMax = build.swing;
  return settings;
}

JPH::SwingTwistConstraintSettings cone(const JointBuild& build, const Pins& pins) {
  JPH::SwingTwistConstraintSettings settings;
  place(settings, pins);
  settings.mPosition1 = pins.from;
  settings.mPosition2 = pins.to;
  settings.mTwistAxis1 = pins.fromAxis;
  settings.mTwistAxis2 = pins.toAxis;
  settings.mPlaneAxis1 = pins.fromSide;
  settings.mPlaneAxis2 = pins.toSide;
  settings.mNormalHalfConeAngle = build.swing;
  settings.mPlaneHalfConeAngle = build.swing;
  settings.mTwistMinAngle = -build.twist;
  settings.mTwistMaxAngle = build.twist;
  return settings;
}

JPH::FixedConstraintSettings weld(const Pins& pins) {
  JPH::FixedConstraintSettings settings;
  place(settings, pins);
  settings.mPoint1 = pins.from;
  settings.mPoint2 = pins.to;
  settings.mAxisX1 = pins.fromAxis;
  settings.mAxisX2 = pins.toAxis;
  settings.mAxisY1 = pins.fromSide;
  settings.mAxisY2 = pins.toSide;
  return settings;
}

JPH::SliderConstraintSettings slide(const JointBuild& build, const Pins& pins) {
  JPH::SliderConstraintSettings settings;
  place(settings, pins);
  settings.mPoint1 = pins.from;
  settings.mPoint2 = pins.to;
  settings.mSliderAxis1 = pins.fromAxis;
  settings.mSliderAxis2 = pins.toAxis;
  settings.mNormalAxis1 = pins.fromSide;
  settings.mNormalAxis2 = pins.toSide;
  settings.mLimitsMin = -build.slack;
  settings.mLimitsMax = build.slack;
  return settings;
}

JPH::DistanceConstraintSettings rope(const JointBuild& build, const Pins& pins) {
  JPH::DistanceConstraintSettings settings;
  place(settings, pins);
  settings.mPoint1 = pins.from;
  settings.mPoint2 = pins.to;
  settings.mMinDistance = 0;
  settings.mMaxDistance = build.slack;
  return settings;
}

}  // namespace

JPH::BodyCreationSettings bodySettings(const BodyRow& row, const JPH::Shape* shape) {
  const BodyBuild& build = row.build;
  // Quem anda sozinho entra na simulação como algo que nada empurra.
  const BodyKind kind = build.walks ? BodyKind::moved : build.kind;
  JPH::BodyCreationSettings settings(shape, JPH::RVec3(joltOf(row.pose.at)), quatOf(row.pose.turn),
                                     motionOf(kind), kind == BodyKind::fixed ? fixedLayer : movingLayer);
  // Nada atravessa parede por ir depressa: o que anda mais que o próprio tamanho em um passo é varrido.
  if (kind == BodyKind::dynamic) settings.mMotionQuality = JPH::EMotionQuality::LinearCast;
  settings.mLinearVelocity = joltOf(row.pose.speed);
  settings.mAngularVelocity = joltOf(row.pose.spin);
  settings.mAllowedDOFs = build.flat ? JPH::EAllowedDOFs::Plane2D : JPH::EAllowedDOFs::All;
  settings.mIsSensor = build.ghost;
  settings.mFriction = row.friction;
  settings.mRestitution = row.bounce;
  settings.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
  settings.mMassPropertiesOverride.mMass = build.mass;
  if (build.shape == BodyShape::mesh) {
    // Uma malha não tem dentro, e por isso não tem inércia. Nada a empurra mesmo.
    settings.mOverrideMassProperties = JPH::EOverrideMassProperties::MassAndInertiaProvided;
    settings.mMassPropertiesOverride.mInertia = JPH::Mat44::sIdentity();
  }
  // O ar não freia. O giro perde um pouco, para nada rolar para sempre.
  settings.mLinearDamping = 0;
  settings.mAngularDamping = 0.05F;
  return settings;
}

JPH::Ref<JPH::TwoBodyConstraint> makeJoint(const JointBuild& build, std::uint32_t priority, JPH::Body& from,
                                           JPH::Body& to) {
  // O Jolt mede do meio da massa; os pinos são medidos de onde o objeto está.
  Pins pins{.from = JPH::RVec3(joltOf(build.fromPin) - from.GetShape()->GetCenterOfMass()),
            .to = JPH::RVec3(joltOf(build.toPin) - to.GetShape()->GetCenterOfMass()),
            .fromAxis = joltOf(build.fromAxis).Normalized(),
            .toAxis = joltOf(build.toAxis).Normalized(),
            .fromSide = sideOf(build.fromSide, joltOf(build.fromAxis).Normalized()),
            .toSide = sideOf(build.toSide, joltOf(build.toAxis).Normalized()),
            .priority = priority};
  switch (build.link) {
    case JointLink::hinge:
      return hinge(build, pins).Create(from, to);
    case JointLink::cone:
      if (onlyTurnsInPlane(from) && onlyTurnsInPlane(to)) turnSides(pins);
      return cone(build, pins).Create(from, to);
    case JointLink::weld:
      return weld(pins).Create(from, to);
    case JointLink::slide:
      return slide(build, pins).Create(from, to);
    case JointLink::rope:
      return rope(build, pins).Create(from, to);
    case JointLink::ball:
      break;
  }
  JPH::PointConstraintSettings settings;
  place(settings, pins);
  settings.mPoint1 = pins.from;
  settings.mPoint2 = pins.to;
  return settings.Create(from, to);
}

void driveJoint(JPH::TwoBodyConstraint& joint, const JointRow& row) {
  const JPH::EMotorState motor = row.strength > 0 ? JPH::EMotorState::Position : JPH::EMotorState::Off;
  const auto tune = [&](JPH::MotorSettings& settings) {
    settings.mSpringSettings.mFrequency = row.stiffness;
    settings.SetTorqueLimit(row.strength);
    settings.SetForceLimit(row.strength);
  };
  if (row.build.link == JointLink::hinge) {
    auto& hinge = static_cast<JPH::HingeConstraint&>(joint);
    tune(hinge.GetMotorSettings());
    hinge.SetMotorState(motor);
    hinge.SetTargetAngle(row.bend.z);
  } else if (row.build.link == JointLink::cone) {
    auto& cone = static_cast<JPH::SwingTwistConstraint&>(joint);
    tune(cone.GetSwingMotorSettings());
    tune(cone.GetTwistMotorSettings());
    // Com o eixo em z, no plano 2D, ele só torce: não há inclinação para o motor buscar.
    const JPH::Body& to = *joint.GetBody2();
    const bool swings = !onlyTurnsInPlane(*joint.GetBody1()) || !onlyTurnsInPlane(to) ||
                        std::abs((to.GetRotation() * joltOf(row.build.toAxis)).GetZ()) < 0.9999F;
    cone.SetSwingMotorState(swings ? motor : JPH::EMotorState::Off);
    cone.SetTwistMotorState(motor);
    cone.SetTargetOrientationBS(quatOf(row.bend));
  } else if (row.build.link == JointLink::slide) {
    auto& slide = static_cast<JPH::SliderConstraint&>(joint);
    tune(slide.GetMotorSettings());
    slide.SetMotorState(motor);
    slide.SetTargetPosition(row.bend.x);
  }
}

}  // namespace adam
