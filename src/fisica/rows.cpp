#include "fisica/rows.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <numbers>
#include <optional>
#include <span>
#include <stdexcept>
#include <string_view>

#include "base/error.hpp"
#include "estado/schema.hpp"
#include "estado/world.hpp"

namespace adam {
namespace {

// Valores que a simulação aguenta sem perder o chão.
constexpr float maxDistance = 1e6F;
constexpr float maxSpeed = 500;
constexpr float minSize = 0.001F;

std::uint32_t required(std::optional<std::uint32_t> index) {
  if (!index) throw std::logic_error("faltam os componentes da física");
  return *index;
}

Error wrong(EntityId id, std::string_view fault) {
  return Error{std::format("física: no objeto {}.{}, {}", id.slot, id.generation, fault)};
}
Error wrong(EntityId id, std::string_view field, std::string_view need) {
  return wrong(id, std::format("{} {}", field, need));
}

bool within(Vec3 v, float limit) {
  return std::abs(v.x) <= limit && std::abs(v.y) <= limit && std::abs(v.z) <= limit;  // falso para NaN
}

std::optional<std::size_t> option(std::span<const std::string_view> names, std::string_view text) {
  const auto found = std::ranges::find(names, text);
  if (found == names.end()) return std::nullopt;
  return static_cast<std::size_t>(found - names.begin());
}

constexpr std::array<std::string_view, 3> kinds = {"dynamic", "fixed", "moved"};
constexpr std::array<std::string_view, 7> shapes = {"box",  "sphere", "capsule", "cylinder",
                                                    "ramp", "hull",   "mesh"};
constexpr std::array<std::string_view, 6> links = {"ball", "hinge", "cone", "weld", "slide", "rope"};

// Que medidas de size cada forma usa.
bool sizeFits(BodyShape shape, Vec3 size) {
  if (!within(size, maxDistance) || !(size.x >= minSize)) return false;
  if (shape == BodyShape::sphere) return true;
  if (!(size.y >= minSize)) return false;
  return shape == BodyShape::capsule || shape == BodyShape::cylinder || size.z >= minSize;
}

// O que as regras escreveram e a simulação não aguenta. Vazio se está tudo certo.
std::string_view faultOf(const BodyPose& pose) {
  if (!within(pose.at, maxDistance)) return "at está longe demais ou não é número";
  if (!within(pose.turn, maxDistance)) return "turn não é um giro válido";
  if (!within(pose.speed, maxSpeed)) return "speed passa de 500 m/s";
  if (!within(pose.spin, maxSpeed)) return "spin passa de 500 rad/s";
  return {};
}
std::string_view faultOf(const BodyBuild& build) {
  if (!sizeFits(build.shape, build.size)) return "size precisa ser maior que zero";
  if (build.shape == BodyShape::capsule && build.size.y <= build.size.x) {
    return "size de capsule precisa de y maior que x";
  }
  const bool model = build.shape == BodyShape::hull || build.shape == BodyShape::mesh;
  if (model && build.solid == 0) return "solid precisa dizer o arquivo de modelo de hull ou mesh";
  if (build.shape == BodyShape::mesh && build.kind == BodyKind::dynamic) {
    return "shape mesh pede kind fixed ou moved. Para cair e ser empurrado, use hull";
  }
  if (build.shape == BodyShape::mesh && build.walks) return "shape de quem tem walker não pode ser mesh";
  if (!(build.mass > 0 && build.mass <= maxDistance)) return "mass precisa ser maior que zero";
  return {};
}

}  // namespace

Columns::Columns(const Schema& schema) {
  const auto field = [&](std::string_view name) { return required(schema.field(name)); };
  body_ = schema.withNeeds(required(schema.component("body")));
  joint_ = schema.withNeeds(required(schema.component("joint")));
  physics_ = required(schema.component("physics"));
  at_ = field("at");
  turn_ = field("turn");
  speed_ = field("speed");
  spin_ = field("spin");
  kind_ = field("kind");
  shape_ = field("shape");
  size_ = field("size");
  mass_ = field("mass");
  friction_ = field("friction");
  bounce_ = field("bounce");
  flat_ = field("flat");
  ghost_ = field("ghost");
  from_ = field("from");
  to_ = field("to");
  link_ = field("link");
  fromPin_ = field("fromPin");
  toPin_ = field("toPin");
  fromAxis_ = field("fromAxis");
  toAxis_ = field("toAxis");
  fromSide_ = field("fromSide");
  toSide_ = field("toSide");
  swing_ = field("swing");
  twist_ = field("twist");
  bend_ = field("bend");
  strength_ = field("strength");
  stiffness_ = field("stiffness");
  gravity_ = field("gravity");
  solid_ = field("solid");
  oneWay_ = field("oneWay");
  group_ = field("group");
  ignores_ = field("ignores");
  slack_ = field("slack");
  walker_ = required(schema.component("walker"));
  stepUp_ = field("stepUp");
  slope_ = field("maxSlope");
  push_ = field("pushForce");
  fallScale_ = field("fallScale");
  grounded_ = field("grounded");
  groundNormal_ = field("groundNormal");
  ground_ = field("ground");
  offGround_ = field("offGround");
  limb_ = schema.component("limb");
  if (limb_) limbOf_ = field("limbOf");
}

Result<BodyRow> Columns::body(const World& world, EntityId id) const {
  const auto kind = option(kinds, world.text(world.read<TextId>(id, kind_)));
  if (!kind) return std::unexpected(wrong(id, "kind", "é dynamic, fixed ou moved"));
  const auto shape = option(shapes, world.text(world.read<TextId>(id, shape_)));
  if (!shape) {
    return std::unexpected(wrong(id, "shape", "é box, sphere, capsule, cylinder, ramp, hull ou mesh"));
  }
  const BodyRow row{
      .build = {.kind = static_cast<BodyKind>(*kind),
                .shape = static_cast<BodyShape>(*shape),
                .size = world.read<Vec3>(id, size_),
                .mass = static_cast<float>(world.read<double>(id, mass_)),
                .flat = world.read<bool>(id, flat_),
                .ghost = world.read<bool>(id, ghost_),
                .oneWay = world.read<bool>(id, oneWay_) ||
                          world.text(world.read<TextId>(id, solid_)).ends_with("#ledges"),
                .walks = world.has(id, walker_),
                .solid = world.read<TextId>(id, solid_).index,
                .group = world.read<TextId>(id, group_).index,
                .ignores = world.read<TextId>(id, ignores_).index,
                .clan = limb_ && world.has(id, *limb_) ? world.read<EntityId>(id, limbOf_).slot + 1 : 0},
      .pose = {.at = world.read<Vec3>(id, at_),
               .turn = world.read<Vec3>(id, turn_),
               .speed = world.read<Vec3>(id, speed_),
               .spin = world.read<Vec3>(id, spin_)},
      .friction = static_cast<float>(world.read<double>(id, friction_)),
      .bounce = static_cast<float>(world.read<double>(id, bounce_)),
  };
  if (const auto fault = faultOf(row.pose); !fault.empty()) return std::unexpected(wrong(id, fault));
  if (const auto fault = faultOf(row.build); !fault.empty()) return std::unexpected(wrong(id, fault));
  if (!(row.friction >= 0 && row.friction <= 100))
    return std::unexpected(wrong(id, "friction", "vai de 0 a 100"));
  if (!(row.bounce >= 0 && row.bounce <= 1)) return std::unexpected(wrong(id, "bounce", "vai de 0 a 1"));
  return row;
}

void Columns::writePose(World& world, EntityId id, const BodyPose& pose) const {
  world.write(id, at_, pose.at);
  world.write(id, turn_, pose.turn);
  world.write(id, speed_, pose.speed);
  world.write(id, spin_, pose.spin);
}

Result<JointRow> Columns::joint(const World& world, EntityId id) const {
  const auto link = option(links, world.text(world.read<TextId>(id, link_)));
  if (!link) return std::unexpected(wrong(id, "link", "é ball, hinge, cone, weld, slide ou rope"));
  const JointRow row{
      .build = {.from = world.read<EntityId>(id, from_),
                .to = world.read<EntityId>(id, to_),
                .link = static_cast<JointLink>(*link),
                .fromPin = world.read<Vec3>(id, fromPin_),
                .toPin = world.read<Vec3>(id, toPin_),
                .fromAxis = world.read<Vec3>(id, fromAxis_),
                .toAxis = world.read<Vec3>(id, toAxis_),
                .fromSide = world.read<Vec3>(id, fromSide_),
                .toSide = world.read<Vec3>(id, toSide_),
                .swing = static_cast<float>(world.read<double>(id, swing_)),
                .twist = static_cast<float>(world.read<double>(id, twist_)),
                .slack = static_cast<float>(world.read<double>(id, slack_))},
      .bend = world.read<Vec3>(id, bend_),
      .strength = static_cast<float>(world.read<double>(id, strength_)),
      .stiffness = static_cast<float>(world.read<double>(id, stiffness_)),
  };
  const JointBuild& build = row.build;
  if (!within(build.fromPin, maxDistance) || !within(build.toPin, maxDistance)) {
    return std::unexpected(wrong(id, "fromPin ou toPin", "não é uma posição válida"));
  }
  const auto unit = [](Vec3 v) {
    return within(v, 2) && std::abs((v.x * v.x) + (v.y * v.y) + (v.z * v.z) - 1) < 1e-3F;
  };
  if (!unit(build.fromAxis) || !unit(build.toAxis)) {
    return std::unexpected(wrong(id, "fromAxis ou toAxis", "precisa ter comprimento 1"));
  }
  const auto across = [&](Vec3 side, Vec3 axis) {
    return side == Vec3{} ||
           (unit(side) && std::abs((side.x * axis.x) + (side.y * axis.y) + (side.z * axis.z)) < 1e-2F);
  };
  if (!across(build.fromSide, build.fromAxis) || !across(build.toSide, build.toAxis)) {
    return std::unexpected(
        wrong(id, "fromSide ou toSide", "é zero ou tem comprimento 1 e fica atravessado no eixo"));
  }
  const auto angle = [](float a) { return a >= 0 && a <= std::numbers::pi_v<float>; };
  if (!angle(build.swing) || !angle(build.twist)) {
    return std::unexpected(wrong(id, "swing ou twist", "vai de 0 a pi"));
  }
  if (!(build.slack >= 0 && build.slack <= maxDistance)) {
    return std::unexpected(wrong(id, "slack", "é 0 ou mais"));
  }
  if (!within(row.bend, maxDistance)) return std::unexpected(wrong(id, "bend", "não é um giro válido"));
  if (!(row.strength >= 0 && row.strength <= 1e9F))
    return std::unexpected(wrong(id, "strength", "é 0 ou mais"));
  if (!(row.stiffness > 0 && row.stiffness <= 60))
    return std::unexpected(wrong(id, "stiffness", "vai de 0 a 60"));
  return row;
}

Result<WalkerRow> Columns::walker(const World& world, EntityId id) const {
  const auto number = [&](std::uint32_t field) { return static_cast<float>(world.read<double>(id, field)); };
  const WalkerRow row{.stepUp = number(stepUp_),
                      .slope = number(slope_),
                      .push = number(push_),
                      .fallScale = number(fallScale_)};
  if (!(row.stepUp >= 0 && row.stepUp <= 100)) return std::unexpected(wrong(id, "stepUp", "vai de 0 a 100"));
  if (!(row.slope >= 0 && row.slope < 90))
    return std::unexpected(wrong(id, "maxSlope", "vai de 0 a 89 graus"));
  if (!(row.push >= 0 && row.push <= 1e9F)) return std::unexpected(wrong(id, "pushForce", "é 0 ou mais"));
  if (!within({row.fallScale, 0, 0}, 100)) return std::unexpected(wrong(id, "fallScale", "vai até 100"));
  return row;
}

void Columns::writeFooting(World& world, EntityId id, const Footing& footing) const {
  world.write(id, grounded_, footing.grounded);
  world.write(id, groundNormal_, footing.normal);
  world.write(id, ground_, footing.ground);
  world.write(id, offGround_, footing.grounded ? 0 : world.read<double>(id, offGround_) + (1.0 / 60));
}

Result<Vec3> Columns::gravity(const World& world) const {
  const EntityId state = world.state();
  if (!world.has(state, physics_)) return Vec3{};
  const auto gravity = world.read<Vec3>(state, gravity_);
  if (!within(gravity, maxSpeed))
    return std::unexpected(Error{"física: gravity não é uma aceleração válida"});
  return gravity;
}

}  // namespace adam
