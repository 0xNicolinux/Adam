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

Error wrong(EntityId id, std::string_view field, std::string_view need) {
  return Error{std::format("física: no objeto {}.{}, {} {}", id.slot, id.generation, field, need)};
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
constexpr std::array<std::string_view, 3> shapes = {"box", "sphere", "capsule"};
constexpr std::array<std::string_view, 3> links = {"ball", "hinge", "cone"};

}  // namespace

Rows::Rows(const Schema& schema) {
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
  swing_ = field("swing");
  twist_ = field("twist");
  bend_ = field("bend");
  strength_ = field("strength");
  stiffness_ = field("stiffness");
  gravity_ = field("gravity");
}

Result<BodyRow> Rows::body(const World& world, EntityId id) const {
  const auto kind = option(kinds, world.text(world.read<TextId>(id, kind_)));
  if (!kind) return std::unexpected(wrong(id, "kind", "é dynamic, fixed ou moved"));
  const auto shape = option(shapes, world.text(world.read<TextId>(id, shape_)));
  if (!shape) return std::unexpected(wrong(id, "shape", "é box, sphere ou capsule"));
  const BodyRow row{
      .build = {.kind = static_cast<BodyKind>(*kind),
                .shape = static_cast<BodyShape>(*shape),
                .size = world.read<Vec3>(id, size_),
                .mass = static_cast<float>(world.read<double>(id, mass_)),
                .flat = world.read<bool>(id, flat_),
                .ghost = world.read<bool>(id, ghost_)},
      .pose = {.at = world.read<Vec3>(id, at_),
               .turn = world.read<Vec3>(id, turn_),
               .speed = world.read<Vec3>(id, speed_),
               .spin = world.read<Vec3>(id, spin_)},
      .friction = static_cast<float>(world.read<double>(id, friction_)),
      .bounce = static_cast<float>(world.read<double>(id, bounce_)),
  };
  if (!within(row.pose.at, maxDistance))
    return std::unexpected(wrong(id, "at", "está longe demais ou não é número"));
  if (!within(row.pose.turn, maxDistance)) return std::unexpected(wrong(id, "turn", "não é um giro válido"));
  if (!within(row.pose.speed, maxSpeed)) return std::unexpected(wrong(id, "speed", "passa de 500 m/s"));
  if (!within(row.pose.spin, maxSpeed)) return std::unexpected(wrong(id, "spin", "passa de 500 rad/s"));
  const Vec3 size = row.build.size;
  const bool round = row.build.shape == BodyShape::sphere;
  const bool tall = row.build.shape == BodyShape::capsule;
  if (!within(size, maxDistance) || size.x < minSize || (!round && size.y < minSize) ||
      (!round && !tall && size.z < minSize)) {
    return std::unexpected(wrong(id, "size", "precisa ser maior que zero"));
  }
  if (tall && size.y <= size.x)
    return std::unexpected(wrong(id, "size", "de capsule precisa de y maior que x"));
  if (!(row.build.mass > 0 && row.build.mass <= maxDistance)) {
    return std::unexpected(wrong(id, "mass", "precisa ser maior que zero"));
  }
  if (!(row.friction >= 0 && row.friction <= 100))
    return std::unexpected(wrong(id, "friction", "vai de 0 a 100"));
  if (!(row.bounce >= 0 && row.bounce <= 1)) return std::unexpected(wrong(id, "bounce", "vai de 0 a 1"));
  return row;
}

void Rows::writePose(World& world, EntityId id, const BodyPose& pose) const {
  world.write(id, at_, pose.at);
  world.write(id, turn_, pose.turn);
  world.write(id, speed_, pose.speed);
  world.write(id, spin_, pose.spin);
}

Result<JointRow> Rows::joint(const World& world, EntityId id) const {
  const auto link = option(links, world.text(world.read<TextId>(id, link_)));
  if (!link) return std::unexpected(wrong(id, "link", "é ball, hinge ou cone"));
  const JointRow row{
      .build = {.from = world.read<EntityId>(id, from_),
                .to = world.read<EntityId>(id, to_),
                .link = static_cast<JointLink>(*link),
                .fromPin = world.read<Vec3>(id, fromPin_),
                .toPin = world.read<Vec3>(id, toPin_),
                .fromAxis = world.read<Vec3>(id, fromAxis_),
                .toAxis = world.read<Vec3>(id, toAxis_),
                .swing = static_cast<float>(world.read<double>(id, swing_)),
                .twist = static_cast<float>(world.read<double>(id, twist_))},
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
  const auto angle = [](float a) { return a >= 0 && a <= std::numbers::pi_v<float>; };
  if (!angle(build.swing) || !angle(build.twist)) {
    return std::unexpected(wrong(id, "swing ou twist", "vai de 0 a pi"));
  }
  if (!within(row.bend, maxDistance)) return std::unexpected(wrong(id, "bend", "não é um giro válido"));
  if (!(row.strength >= 0 && row.strength <= 1e9F))
    return std::unexpected(wrong(id, "strength", "é 0 ou mais"));
  if (!(row.stiffness > 0 && row.stiffness <= 60))
    return std::unexpected(wrong(id, "stiffness", "vai de 0 a 60"));
  return row;
}

Result<Vec3> Rows::gravity(const World& world) const {
  const EntityId state = world.state();
  if (!world.has(state, physics_)) return Vec3{};
  const auto gravity = world.read<Vec3>(state, gravity_);
  if (!within(gravity, maxSpeed))
    return std::unexpected(Error{"física: gravity não é uma aceleração válida"});
  return gravity;
}

}  // namespace adam
