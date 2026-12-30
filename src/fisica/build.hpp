#pragma once
// Primeiro, como o Jolt pede.
#include <Jolt/Jolt.h>
//
#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/Shape.h>
#include <Jolt/Physics/Constraints/TwoBodyConstraint.h>

#include <cstdint>

#include "fisica/rows.hpp"

namespace adam {

[[nodiscard]] JPH::BodyCreationSettings bodySettings(const BodyRow& row, const JPH::Shape* shape);

// A prioridade é o lugar do objeto: dá às juntas uma ordem que não depende de quando nasceram.
[[nodiscard]] JPH::Ref<JPH::TwoBodyConstraint> makeJoint(const JointBuild& build, std::uint32_t priority,
                                                         JPH::Body& from, JPH::Body& to);
// O que pode mudar sem refazer a junta: a pose buscada e a força do motor.
void driveJoint(JPH::TwoBodyConstraint& joint, const JointRow& row);

}  // namespace adam
