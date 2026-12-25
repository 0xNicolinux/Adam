#include "fisica/build.hpp"

#include <Jolt/Core/Reference.h>
#include <Jolt/Math/Real.h>
#include <Jolt/Physics/Body/AllowedDOFs.h>
#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/MotionType.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/Shape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Constraints/Constraint.h>
#include <Jolt/Physics/Constraints/HingeConstraint.h>
#include <Jolt/Physics/Constraints/MotorSettings.h>
#include <Jolt/Physics/Constraints/PointConstraint.h>
#include <Jolt/Physics/Constraints/SwingTwistConstraint.h>
#include <Jolt/Physics/Constraints/TwoBodyConstraint.h>
#include <Jolt/Physics/PhysicsSettings.h>

#include <algorithm>
#include <cstdint>

#include "estado/schema.hpp"
#include "fisica/jolt_world.hpp"
#include "fisica/rotation.hpp"
#include "fisica/rows.hpp"

namespace adam {
namespace {

JPH::ShapeRefC makeShape(const BodyBuild& build) {
  const Vec3 size = build.size;
  switch (build.shape) {
    case BodyShape::sphere:
      return new JPH::SphereShape(size.x / 2);
    case BodyShape::capsule:
      return new JPH::CapsuleShape((size.y - size.x) / 2, size.x / 2);
    case BodyShape::box:
      break;
  }
  // As quinas são arredondadas por dentro; em caixas pequenas, menos.
  const float thin = std::min({size.x, size.y, size.z}) / 2;
  return new JPH::BoxShape(joltOf(size) / 2, std::min(JPH::cDefaultConvexRadius, thin / 4));
}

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

}  // namespace

JPH::BodyCreationSettings bodySettings(const BodyRow& row) {
  const BodyBuild& build = row.build;
  JPH::BodyCreationSettings settings(makeShape(build), JPH::RVec3(joltOf(row.pose.at)), quatOf(row.pose.turn),
                                     motionOf(build.kind),
                                     build.kind == BodyKind::fixed ? fixedLayer : movingLayer);
  settings.mLinearVelocity = joltOf(row.pose.speed);
  settings.mAngularVelocity = joltOf(row.pose.spin);
  settings.mAllowedDOFs = build.flat ? JPH::EAllowedDOFs::Plane2D : JPH::EAllowedDOFs::All;
  settings.mIsSensor = build.ghost;
  settings.mFriction = row.friction;
  settings.mRestitution = row.bounce;
  settings.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
  settings.mMassPropertiesOverride.mMass = build.mass;
  // O ar não freia. O giro perde um pouco, para nada rolar para sempre.
  settings.mLinearDamping = 0;
  settings.mAngularDamping = 0.05F;
  return settings;
}

JPH::Ref<JPH::TwoBodyConstraint> makeJoint(const JointBuild& build, std::uint32_t priority, JPH::Body& from,
                                           JPH::Body& to) {
  const auto place = [&](auto& settings) {
    settings.mSpace = JPH::EConstraintSpace::LocalToBodyCOM;
    settings.mConstraintPriority = priority;
  };
  const JPH::Vec3 fromAxis = joltOf(build.fromAxis).Normalized();
  const JPH::Vec3 toAxis = joltOf(build.toAxis).Normalized();
  if (build.link == JointLink::hinge) {
    JPH::HingeConstraintSettings settings;
    place(settings);
    settings.mPoint1 = JPH::RVec3(joltOf(build.fromPin));
    settings.mPoint2 = JPH::RVec3(joltOf(build.toPin));
    settings.mHingeAxis1 = fromAxis;
    settings.mHingeAxis2 = toAxis;
    settings.mNormalAxis1 = fromAxis.GetNormalizedPerpendicular();
    settings.mNormalAxis2 = toAxis.GetNormalizedPerpendicular();
    settings.mLimitsMin = -build.swing;
    settings.mLimitsMax = build.swing;
    return settings.Create(from, to);
  }
  if (build.link == JointLink::cone) {
    JPH::SwingTwistConstraintSettings settings;
    place(settings);
    settings.mPosition1 = JPH::RVec3(joltOf(build.fromPin));
    settings.mPosition2 = JPH::RVec3(joltOf(build.toPin));
    settings.mTwistAxis1 = fromAxis;
    settings.mTwistAxis2 = toAxis;
    settings.mPlaneAxis1 = fromAxis.GetNormalizedPerpendicular();
    settings.mPlaneAxis2 = toAxis.GetNormalizedPerpendicular();
    settings.mNormalHalfConeAngle = build.swing;
    settings.mPlaneHalfConeAngle = build.swing;
    settings.mTwistMinAngle = -build.twist;
    settings.mTwistMaxAngle = build.twist;
    return settings.Create(from, to);
  }
  JPH::PointConstraintSettings settings;
  place(settings);
  settings.mPoint1 = JPH::RVec3(joltOf(build.fromPin));
  settings.mPoint2 = JPH::RVec3(joltOf(build.toPin));
  return settings.Create(from, to);
}

void driveJoint(JPH::TwoBodyConstraint& joint, const JointRow& row) {
  const JPH::EMotorState motor = row.strength > 0 ? JPH::EMotorState::Position : JPH::EMotorState::Off;
  const auto tune = [&](JPH::MotorSettings& settings) {
    settings.mSpringSettings.mFrequency = row.stiffness;
    settings.SetTorqueLimit(row.strength);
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
    cone.SetSwingMotorState(motor);
    cone.SetTwistMotorState(motor);
    cone.SetTargetOrientationBS(quatOf(row.bend));
  }
}

}  // namespace adam
