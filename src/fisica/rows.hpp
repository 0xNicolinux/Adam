#pragma once
#include <cstdint>

#include "base/error.hpp"
#include "estado/schema.hpp"
#include "estado/world.hpp"

namespace adam {

enum class BodyKind : std::uint8_t { dynamic, fixed, moved };
enum class BodyShape : std::uint8_t { box, sphere, capsule };
enum class JointLink : std::uint8_t { ball, hinge, cone };

// O que define um corpo. Mudar algo aqui o refaz.
struct BodyBuild {
  BodyKind kind = BodyKind::dynamic;
  BodyShape shape = BodyShape::box;
  Vec3 size;
  float mass = 0;
  bool flat = false, ghost = false;
  bool operator==(const BodyBuild&) const = default;
};

// O que se move.
struct BodyPose {
  Vec3 at, turn, speed, spin;
  bool operator==(const BodyPose&) const = default;
};

struct BodyRow {
  BodyBuild build;
  BodyPose pose;
  float friction = 0, bounce = 0;
};

struct JointBuild {
  EntityId from, to;
  JointLink link = JointLink::ball;
  Vec3 fromPin, toPin, fromAxis, toAxis;
  float swing = 0, twist = 0;
  bool operator==(const JointBuild&) const = default;
};

struct JointRow {
  JointBuild build;
  Vec3 bend;
  float strength = 0, stiffness = 0;
};

// Lê e escreve as colunas de body e joint, conferindo os valores.
class Rows {
 public:
  explicit Rows(const Schema& schema);

  [[nodiscard]] Result<BodyRow> body(const World& world, EntityId id) const;
  void writePose(World& world, EntityId id, const BodyPose& pose) const;
  [[nodiscard]] Result<JointRow> joint(const World& world, EntityId id) const;
  [[nodiscard]] Result<Vec3> gravity(const World& world) const;

  [[nodiscard]] std::uint64_t bodyMask() const { return World::bit(body_); }
  [[nodiscard]] std::uint64_t jointMask() const { return World::bit(joint_); }

 private:
  std::uint32_t body_, joint_, physics_;
  std::uint32_t at_, turn_, speed_, spin_, kind_, shape_, size_, mass_, friction_, bounce_, flat_, ghost_;
  std::uint32_t from_, to_, link_, fromPin_, toPin_, fromAxis_, toAxis_, swing_, twist_, bend_, strength_,
      stiffness_;
  std::uint32_t gravity_;
};

}  // namespace adam
