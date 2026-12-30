#pragma once
#include <cstdint>

#include "base/error.hpp"
#include "estado/schema.hpp"
#include "estado/world.hpp"

namespace adam {

enum class BodyKind : std::uint8_t { dynamic, fixed, moved };
enum class BodyShape : std::uint8_t { box, sphere, capsule, cylinder, ramp, hull, mesh };
enum class JointLink : std::uint8_t { ball, hinge, cone, weld, slide, rope };

// O que define um corpo. Mudar algo aqui o refaz.
struct BodyBuild {
  BodyKind kind = BodyKind::dynamic;
  BodyShape shape = BodyShape::box;
  Vec3 size;
  float mass = 0;
  bool flat = false, ghost = false, oneWay = false;
  bool walks = false;  // tem walker: quem o move é o módulo dos personagens
  // Os textos, pelo número deles no mundo.
  std::uint32_t solid = 0, group = 0, ignores = 0;
  std::uint32_t clan = 0;  // de quem é este pedaço de um corpo caído: o lugar dele, contado de 1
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
  Vec3 fromPin, toPin, fromAxis, toAxis, fromSide, toSide;
  float swing = 0, twist = 0, slack = 0;
  bool operator==(const JointBuild&) const = default;
};

struct JointRow {
  JointBuild build;
  Vec3 bend;
  float strength = 0, stiffness = 0;
};

// O jeito de andar de um personagem.
struct WalkerRow {
  float stepUp = 0, slope = 0, push = 0, fallScale = 0;
};
// O que ele descobriu do chão neste passo.
struct Footing {
  bool grounded = false;
  Vec3 normal;
  EntityId ground;
};

// Lê e escreve as colunas de body, joint e walker, conferindo os valores.
class Columns {
 public:
  explicit Columns(const Schema& schema);

  [[nodiscard]] Result<BodyRow> body(const World& world, EntityId id) const;
  void writePose(World& world, EntityId id, const BodyPose& pose) const;
  [[nodiscard]] Result<JointRow> joint(const World& world, EntityId id) const;
  [[nodiscard]] Result<WalkerRow> walker(const World& world, EntityId id) const;
  void writeFooting(World& world, EntityId id, const Footing& footing) const;
  [[nodiscard]] Result<Vec3> gravity(const World& world) const;

  [[nodiscard]] std::uint64_t bodyMask() const { return body_; }
  [[nodiscard]] std::uint64_t jointMask() const { return joint_; }

 private:
  std::uint64_t body_, joint_;
  std::uint32_t physics_, walker_;
  std::optional<std::uint32_t> limb_;  // vazio se o mundo não tem personagens
  std::uint32_t at_, turn_, speed_, spin_, kind_, shape_, size_, mass_, friction_, bounce_, flat_, ghost_,
      solid_, oneWay_, group_, ignores_;
  std::uint32_t from_, to_, link_, fromPin_, toPin_, fromAxis_, toAxis_, fromSide_, toSide_, swing_, twist_,
      bend_, strength_, stiffness_, slack_;
  std::uint32_t stepUp_, slope_, push_, fallScale_, grounded_, groundNormal_, ground_, offGround_,
      limbOf_ = 0;
  std::uint32_t gravity_;
};

}  // namespace adam
