#include "jogo/limbs.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <numbers>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "animacao/pose.hpp"
#include "base/error.hpp"
#include "base/math.hpp"
#include "estado/columns.hpp"
#include "estado/model.hpp"
#include "estado/moves.hpp"
#include "estado/probe.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"
#include "estado/world.hpp"
#include "jogo/actors.hpp"
#include "jogo/library.hpp"
#include "jogo/rising.hpp"
#include "jogo/room.hpp"

namespace adam {
namespace {

Placed undone(const Placed& placed) {
  const Quat back = inverse(placed.turn);
  return {.turn = back, .at = back * (placed.at * -1)};
}

// Um pedaço, medido no modelo em repouso.
struct Piece {
  std::size_t bone = 0;
  std::optional<std::size_t> above;  // o pedaço em que se prende
  Placed inBone;                     // o corpo em relação ao osso
  float width = 0, tall = 0;         // da cápsula; sem comprimento, é uma bola
  // A junta, no espaço do corpo de cima e no deste.
  Vec3 fromPin, toPin, fromAxis, toAxis, fromSide, toSide;
  float middle = 0, swing = 0;  // em um joelho, o meio da abertura e quanto ela vai para cada lado
};

Vec3 across(Vec3 axis) {
  return normalized(cross(axis, std::abs(axis.x) < 0.7F ? Vec3{1, 0, 0} : Vec3{0, 1, 0}));
}

void attach(const Limb& limb, const Placed& own, const Placed& above, Vec3 at, Vec3 along, Piece& piece) {
  const bool bends = length(limb.hinge) > 0;
  const Vec3 axis = bends ? normalized(limb.hinge) : along;
  const Vec3 side = across(axis);
  piece.middle = bends ? (limb.least + limb.most) / 2 : 0;
  piece.swing = bends ? (limb.most - limb.least) / 2 : limb.swing;
  const Quat back = inverse(own.turn);
  const Quat aboveBack = inverse(above.turn);
  piece.fromPin = aboveBack * (at - above.at);
  piece.toPin = back * (at - own.at);
  piece.fromAxis = normalized(aboveBack * axis);
  piece.toAxis = normalized(back * axis);
  piece.fromSide = normalized(aboveBack * side);
  // O zero da junta fica no meio da abertura, que quase nunca é o repouso.
  piece.toSide = normalized(back * (around(axis, -piece.middle) * side));
}

Result<std::vector<Piece>> piecesOf(const ModelFile& model, const Moves& moves) {
  if (moves.limbs.empty()) return std::unexpected(Error{"limp pede limbs no arquivo de movimentos"});
  std::vector<Placed> rests;
  rests.reserve(model.joints.size());
  for (const Joint& joint : model.joints) rests.push_back(joint.rest);
  const std::vector<Placed> bones = inModel(model, rests);
  std::vector<Piece> out;
  std::vector<Placed> bodies;
  for (const Limb& limb : moves.limbs) {
    const auto bone = jointIn(model, limb.bone);
    if (!bone) return std::unexpected(bone.error());
    const Vec3 at = bones[*bone].at;
    Vec3 end = at + limb.reach;
    if (!limb.tip.empty()) {
      const auto tip = jointIn(model, limb.tip);
      if (!tip) return std::unexpected(tip.error());
      end = bones[*tip].at;
    }
    const float reach = length(end - at);
    const Vec3 along = reach > 1e-4F ? normalized(end - at) : Vec3{0, 1, 0};
    const Placed body{.turn = between({0, 1, 0}, along), .at = (at + end) * 0.5F};
    Piece piece{.bone = *bone,
                .above = {},
                .inBone = undone(bones[*bone]) * body,
                .width = limb.radius * 2,
                .tall = reach > 1e-4F ? reach + (limb.radius * 2) : 0};
    for (auto up = model.joints[*bone].parent; up && !piece.above; up = model.joints[*up].parent) {
      const auto found = std::ranges::find(out, *up, &Piece::bone);
      if (found != out.end()) piece.above = static_cast<std::size_t>(found - out.begin());
    }
    if (piece.above) {
      attach(limb, body, bodies[*piece.above], at, along, piece);
    } else if (!out.empty()) {
      return std::unexpected(Error{
          std::format("limbs: “{}” não tem um pedaço acima dele; ponha os de cima primeiro", limb.bone)});
    }
    out.push_back(piece);
    bodies.push_back(body);
  }
  return out;
}

// Os pedaços de um corpo caído, pelo número deles.
std::vector<EntityId> limbsOf(const World& world, EntityId owner, std::size_t count) {
  std::vector<EntityId> found;
  world.each(World::bit(engineComponent(world, "limb")), found);
  std::vector<EntityId> out(count);
  for (const EntityId id : found) {
    const EntityView limb(world, id);
    const auto index = static_cast<std::size_t>(std::max(limb.number("limbIndex"), 0.0));
    if (limb.get<EntityId>("limbOf") == owner && index < count) out[index] = id;
  }
  return out;
}

// Os pedaços deixam de ser deste corpo e somem.
void abandon(World& world, EntityId owner, std::size_t count) {
  for (const EntityId id : limbsOf(world, owner, count)) {
    if (id == EntityId{} || !world.alive(id)) continue;
    EntityFields(world, id).set("limbOf", EntityId{});
    world.destroy(id);
  }
}

struct Falling {
  const Moves& moves;
  const ModelFile& model;
};

Result<void> spawnLimbs(World& world, EntityId owner, const Falling& of) {
  EntityFields own(world, owner);
  const auto pieces = piecesOf(of.model, of.moves);
  if (!pieces) return std::unexpected(pieces.error());
  const auto layers = layersOf(of.model, showingOf(world, owner, of.moves, of.model));
  if (!layers) return std::unexpected(layers.error());
  std::vector<Placed> pose =
      blendLayers(of.model, *layers, {.slant = static_cast<float>(own.number("actorSlant"))});
  const Whereabouts where = whereIs(world, owner);
  if (own.number("actorRise") > 0) {
    auto risen = risingPose(world, owner, of.moves, of.model, where, pose);
    if (!risen) return std::unexpected(risen.error());
    pose = *std::move(risen);
    abandon(world, owner, pieces->size());
  }
  const bool solid = own.has("body");
  const Vec3 speed = solid ? own.vector("speed") : Vec3{};
  const std::string ignores = solid ? std::string(own.text("ignores")) : "";
  float highest = 0.01F;
  for (const Placed& bone : pose) highest = std::max(highest, bone.at.y);
  std::vector<EntityId> made;
  for (std::size_t i = 0; i < pieces->size(); ++i) {
    const Piece& piece = (*pieces)[i];
    const Limb& limb = of.moves.limbs[i];
    const auto id = world.spawn();
    if (!id) return std::unexpected(Error{"não cabem mais objetos na partida"});
    for (const char* const name : {"place", "body", "limb", "buoy"})
      world.add(*id, engineComponent(world, name));
    EntityFields body(world, *id);
    const Placed inside = pose[piece.bone] * piece.inBone;
    const Placed placed = where.placed * Placed{.turn = inside.turn, .at = inside.at * where.size};
    body.set("at", placed.at);
    body.set("turn", turnFrom(placed.turn));
    body.setText("shape", piece.tall > 0 ? "capsule" : "sphere");
    body.set("size", Vec3{piece.width, piece.tall, 0} * where.size);
    body.set("mass", static_cast<double>(limb.mass));
    body.set("friction", 0.8);
    body.set("buoyRest", 0.93);  // na água, um corpo boia quase todo afundado
    // Quem leva um tranco cai girando: o alto do corpo vai mais depressa.
    body.set("speed", speed + own.vector("limpPush") * (0.5F + (inside.at.y / highest)));
    body.set("flat", solid && own.get<bool>("flat"));
    body.setText("group", "limb");
    body.setText("ignores", ignores);
    body.set("limbOf", owner);
    body.set("limbIndex", static_cast<double>(i));
    made.push_back(*id);
    if (!piece.above) continue;
    world.add(*id, engineComponent(world, "joint"));
    const bool bends = length(limb.hinge) > 0;
    body.set("from", made[*piece.above]);
    body.set("to", *id);
    body.setText("link", bends ? "hinge" : "cone");
    body.set("fromPin", piece.fromPin * where.size);
    body.set("toPin", piece.toPin * where.size);
    body.set("fromAxis", piece.fromAxis);
    body.set("toAxis", piece.toAxis);
    body.set("fromSide", piece.fromSide);
    body.set("toSide", piece.toSide);
    body.set("swing", static_cast<double>(piece.swing));
    body.set("twist", static_cast<double>(limb.twist));
    // Um resto de força puxa de volta para o repouso: sem ele, o corpo cai como um pano.
    body.set("bend", Vec3{0, 0, -piece.middle});
    body.set("strength", static_cast<double>(limb.firm * limb.mass * 0.3F));
    body.set("stiffness", 2.0);
  }
  return {};
}

// O objeto acompanha o meio do corpo, sem tocar em nada: a câmera e quem o procura o acham lá.
void carry(EntityFields& own, const World& world, EntityId middle) {
  if (middle == EntityId{} || !world.alive(middle)) return;
  own.set("at", EntityView(world, middle).vector("at"));
  if (own.has("body")) own.set("speed", Vec3{});
}

// O corpo inteiro vai se arrastando para um lado: o quadril e o peito puxam, um de cada vez, e o resto segue.
void drag(World& world, const Moves& moves, const std::vector<EntityId>& limbs, Vec3 way) {
  way.y = 0;
  const Vec3 along = normalized(way) * std::min(length(way) * 6, 0.9F);
  const Vec3 side = cross({0, 1, 0}, along);
  for (std::size_t i = 0; i < limbs.size(); ++i) {
    if (limbs[i] == EntityId{} || !world.alive(limbs[i])) continue;
    EntityFields body(world, limbs[i]);
    // Os da esquerda e os da direita em tempos opostos, como quem engatinha.
    const auto sway = static_cast<float>(
        sin((static_cast<double>(world.frame()) * 0.13) + (i % 2 == 0 ? 0 : std::numbers::pi)));
    const float held = i < 2 ? 0.0F : 0.6F;
    const Vec3 now = body.vector("speed");
    const Vec3 speed = now * held + (along * (1 + (sway * 0.5F)) + side * (sway * 0.25F)) * (1 - held);
    body.set("speed", Vec3{speed.x, now.y, body.get<bool>("flat") ? 0 : speed.z});
    const Limb& limb = moves.limbs[i];
    if (!(length(limb.hinge) > 0)) continue;
    // Joelhos e cotovelos dobram e esticam, empurrando; um braço leve não chega a se erguer no ar.
    const float most = std::abs(limb.least) > std::abs(limb.most) ? limb.least : limb.most;
    body.set("bend", Vec3{0, 0, (most * (0.3F + (sway * 0.25F))) - ((limb.least + limb.most) / 2)});
    body.set("strength", static_cast<double>(limb.mass * limb.mass * 0.8F));
    body.set("stiffness", 4.0);
  }
}

// Se ele cabe de pé, põe o corpo da física lá. Se não, arrasta-o para onde couber.
Result<bool> standUp(World& world, Probe& probe, EntityId id, const Moves& moves,
                     const std::vector<EntityId>& limbs) {
  EntityFields own(world, id);
  if (!own.has("body")) return true;
  if (!limbs.empty()) carry(own, world, limbs.front());
  Room room(world, probe, id);
  const Vec3 low = own.vector("at");
  const bool crawls = own.get<bool>("actorCrawls");
  const Vec3 left = own.vector("actorSpot") - low;
  const bool there = crawls && length({left.x, 0, left.z}) < 0.15F;
  const auto free = room.at(low, crawls && !there);
  if (!free) return std::unexpected(free.error());
  if (*free) {
    own.set("at", **free);
    own.set("ghost", own.get<bool>("actorGhost"));
    own.set("actorCrawls", false);
    return true;
  }
  // Procurar custa: algumas vezes por segundo enquanto não há lugar, e de vez em quando no caminho.
  if ((world.frame() + id.slot) % (crawls ? 90 : 10) == 0) {
    const auto spot = room.near(low);
    if (!spot) return std::unexpected(spot.error());
    own.set("actorCrawls", spot->has_value());
    if (*spot) own.set("actorSpot", **spot);
  }
  if (own.get<bool>("actorCrawls")) drag(world, moves, limbs, own.vector("actorSpot") - low);
  return false;
}

// Os pedaços param onde estão, só para lembrar a pose de que ele se levanta.
Result<void> startRising(World& world, Probe& probe, EntityId id, const Falling& of,
                         const std::vector<EntityId>& limbs) {
  EntityFields own(world, id);
  const auto stands = standUp(world, probe, id, of.moves, limbs);
  if (!stands) return std::unexpected(stands.error());
  if (!*stands) return {};
  own.set("actorLimp", false);
  own.set("actorReady", false);
  const bool whole =
      std::ranges::all_of(limbs, [&](EntityId limb) { return limb != EntityId{} && world.alive(limb); });
  if (!(of.moves.rising > 0) || !whole) {
    abandon(world, id, limbs.size());
    return {};
  }
  const auto pose = fallenPose(world, id, of.moves, of.model, whereIs(world, id));
  if (!pose) return std::unexpected(pose.error());
  own.set("actorYaw", yawToRise(of.model, of.moves, *pose, own.number("actorYaw")));
  own.set("actorReady", true);
  own.set("actorSlant", 0.0);
  own.set("actorRise", 1.0);
  // Cada tombo termina de um jeito, sempre o mesmo na mesma partida.
  own.set("actorGesture", static_cast<double>(((world.frame() * 7) + (id.slot * std::uint64_t{5})) / 3 % 4));
  for (const EntityId limb : limbs) {
    for (const char* const name : {"joint", "body"}) {
      if (world.has(limb, engineComponent(world, name))) world.remove(limb, engineComponent(world, name));
    }
  }
  return {};
}

// Continua a se levantar. No fim, os pedaços somem.
void keepRising(World& world, EntityId id, const Moves& moves) {
  EntityFields own(world, id);
  const double step = 1 / (60 * std::max<double>(moves.rising, 0.001));
  const double left = std::max(own.number("actorRise") - step, 0.0);
  own.set("actorRise", left);
  if (left <= 0) abandon(world, id, moves.limbs.size());
}

Result<void> stepOne(World& world, Library& library, Probe& probe, EntityId id) {
  EntityFields own(world, id);
  const bool limp = own.get<bool>("limp");
  const bool fallen = own.get<bool>("actorLimp");
  const bool rises = own.number("actorRise") > 0;
  if (!limp && !fallen && !rises) return {};
  const auto moves = library.moves(std::string(own.text("actorMoves")));
  if (!moves) return std::unexpected(moves.error());
  const std::size_t count = (*moves)->limbs.size();
  if (limp && !fallen) {
    const auto model = library.model(std::string(own.text("model")));
    if (!model) return std::unexpected(model.error());
    if ((*model)->joints.empty()) return std::unexpected(Error{"limp só vale em um .glb com ossos"});
    if (auto done = spawnLimbs(world, id, {.moves = **moves, .model = **model}); !done) return done;
    own.set("actorLimp", true);
    own.set("actorRise", 0.0);
    own.set("actorCrawls", false);
    if (own.has("body")) {
      own.set("actorGhost", own.get<bool>("ghost"));
      own.set("ghost", true);
    }
  }
  if (!limp && !fallen) {
    keepRising(world, id, **moves);
    return {};
  }
  const std::vector<EntityId> limbs = limbsOf(world, id, count);
  if (limp) {
    if (!limbs.empty()) carry(own, world, limbs.front());
    return {};
  }
  const auto model = library.model(std::string(own.text("model")));
  if (!model) return std::unexpected(model.error());
  return startRising(world, probe, id, {.moves = **moves, .model = **model}, limbs);
}

}  // namespace

Result<void> stepLimbs(World& world, Library& library, Probe& probe) {
  std::vector<EntityId> list;
  world.each(World::bit(engineComponent(world, "limb")), list);
  // O dono saiu da partida: os pedaços vão junto.
  for (const EntityId id : list) {
    const auto owner = EntityView(world, id).get<EntityId>("limbOf");
    if (!world.alive(owner) || !EntityView(world, owner).has("actor")) world.destroy(id);
  }
  world.each(World::bit(engineComponent(world, "actor")) | World::bit(engineComponent(world, "look")), list);
  for (const EntityId id : list) {
    if (auto done = stepOne(world, library, probe, id); !done)
      return std::unexpected(
          Error{done.error().message, std::string(EntityView(world, id).text("actorMoves"))});
  }
  return {};
}

Result<std::vector<Placed>> fallenPose(const World& world, EntityId id, const Moves& moves,
                                       const ModelFile& model, const Whereabouts& where) {
  const auto pieces = piecesOf(model, moves);
  if (!pieces) return std::unexpected(pieces.error());
  const std::vector<EntityId> limbs = limbsOf(world, id, pieces->size());
  const Placed inside = undone(where.placed);
  std::vector<Placed> out(model.joints.size());
  for (std::size_t bone = 0; bone < out.size(); ++bone) {
    const Joint& joint = model.joints[bone];
    out[bone] = joint.parent ? out[*joint.parent] * joint.rest : joint.rest;
    const auto piece = std::ranges::find(*pieces, bone, &Piece::bone);
    if (piece == pieces->end()) continue;
    const EntityId limb = limbs[static_cast<std::size_t>(piece - pieces->begin())];
    // Um pedaço que as regras apagaram vai com o de cima, como em repouso.
    if (limb == EntityId{} || !world.alive(limb)) continue;
    const EntityView body(world, limb);
    Placed placed = inside * Placed{.turn = quatFrom(body.vector("turn")), .at = body.vector("at")};
    placed.at = placed.at * (1 / where.size);
    out[bone] = placed * undone(piece->inBone);
  }
  return out;
}

}  // namespace adam
