#include "jogo/figures.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include "animacao/pose.hpp"
#include "base/error.hpp"
#include "estado/columns.hpp"
#include "estado/model.hpp"
#include "estado/moves.hpp"
#include "estado/probe.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"
#include "estado/world.hpp"
#include "jogo/actors.hpp"
#include "jogo/library.hpp"
#include "jogo/limbs.hpp"
#include "jogo/rising.hpp"

namespace adam {
namespace {

constexpr std::uint32_t spriteLayers = 32;

std::uint32_t fieldOf(const World& world, std::string_view name) {
  const auto field = world.schema().field(name);
  if (!field) throw std::logic_error("faltam os componentes visuais");
  return *field;
}

std::vector<EntityId> having(const World& world, std::string_view component) {
  std::vector<EntityId> found;
  if (const auto index = world.schema().component(component)) {
    world.each(world.schema().withNeeds(*index), found);
  }
  return found;
}

template <class T>
T fieldIn(const World& world, EntityId id, std::string_view name) {
  return world.read<T>(id, fieldOf(world, name));
}

std::string textIn(const World& world, EntityId id, std::string_view name) {
  return std::string(world.text(fieldIn<TextId>(world, id, name)));
}

// O que as regras pedem de um objeto, com os lugares ainda na cena.
struct Wishes {
  std::vector<EntityId> motions, reaches;
};

std::map<std::uint32_t, Wishes> readWishes(const World& world) {
  std::map<std::uint32_t, Wishes> out;
  for (const EntityId id : having(world, "motion")) {
    const auto of = fieldIn<EntityId>(world, id, "figure");
    if (world.alive(of)) out[of.slot].motions.push_back(id);
  }
  for (const EntityId id : having(world, "reach")) {
    const auto of = fieldIn<EntityId>(world, id, "reacher");
    if (world.alive(of)) out[of.slot].reaches.push_back(id);
  }
  return out;
}

// O ator e o arquivo dos movimentos dele.
struct Acting {
  std::shared_ptr<const Moves> moves;
  Placed base;  // o modelo em relação ao objeto
};

Result<std::optional<Acting>> readActing(const World& world, EntityId id, Library& library) {
  const auto component = world.schema().component("actor");
  if (!component || !world.has(id, *component)) return std::nullopt;
  auto moves = library.moves(textIn(world, id, "actorMoves"));
  if (!moves) return std::unexpected(std::move(moves).error());
  return Acting{.moves = *std::move(moves), .base = standing(world, id)};
}

// Tudo o que o objeto mostra agora: o que o ator escolheu e o que as regras puseram em motion.
std::vector<Showing> readShowing(const World& world, EntityId id, const ModelFile& model,
                                 const Wishes& wishes, const std::optional<Acting>& acting) {
  std::vector<Showing> out;
  if (acting) out = showingOf(world, id, *acting->moves, model);
  for (const EntityId motion : wishes.motions) {
    out.push_back({.clip = textIn(world, motion, "clip"),
                   .moment = fieldIn<double>(world, motion, "moment"),
                   .weight = static_cast<float>(fieldIn<double>(world, motion, "weight")),
                   .loops = fieldIn<bool>(world, motion, "loops")});
  }
  return out;
}

// Desenhos não se misturam: aparece o quadro do movimento de maior peso.
Result<std::size_t> readFrame(const ModelFile& model, const std::vector<Showing>& showing) {
  const auto top = std::ranges::max_element(showing, {}, &Showing::weight);
  if (top == showing.end()) return model.reels.front().first;
  const auto reel = std::ranges::find(model.reels, top->clip, &Reel::name);
  if (reel == model.reels.end()) return std::unexpected(unknownClip(top->clip));
  // A folga desfaz o arredondamento de quem somou sexagésimos.
  double frame = std::floor((top->moment * static_cast<double>(reel->rate)) + 1e-6);
  const auto count = static_cast<double>(reel->count);
  if (top->loops) frame -= std::floor(frame / count) * count;
  frame = std::isfinite(frame) ? std::clamp(frame, 0.0, count - 1) : 0;
  return reel->first + static_cast<std::size_t>(frame);
}

Result<Posture> readPosture(const World& world, EntityId id, const ModelFile& model, const Wishes& wishes,
                            const Whereabouts& where) {
  Posture out;
  if (const auto actor = world.schema().component("actor"); actor && world.has(id, *actor))
    out.slant = static_cast<float>(fieldIn<double>(world, id, "actorSlant"));
  const auto component = world.schema().component("posture");
  if (component && world.has(id, *component)) {
    out.lean = quatFrom(inverse(where.placed.turn) * fieldIn<Vec3>(world, id, "lean"));
    out.gaze = where.inside(fieldIn<Vec3>(world, id, "gaze"));
    out.heed = static_cast<float>(std::clamp(fieldIn<double>(world, id, "heed"), 0.0, 1.0));
  }
  for (const EntityId reach : wishes.reaches) {
    const std::string name = textIn(world, reach, "limb");
    const auto joint = jointIn(model, name);
    if (!joint) return std::unexpected(joint.error());
    out.reaches.push_back({.tip = *joint,
                           .goal = where.inside(fieldIn<Vec3>(world, reach, "goal")),
                           .grip = static_cast<float>(fieldIn<double>(world, reach, "grip"))});
  }
  return out;
}

}  // namespace

void Figures::restart() {
  bodies_.clear();
  frame_.reset();
}

// O que um ator faz com a pose dos movimentos: cai, levanta-se ou pisa no chão que há embaixo dele.
Result<void> Figures::act(const World& world, EntityId id, const Moves& moves, const ModelFile& model,
                          const Whereabouts& where, Probe* ground, const Posture& posture, Body& body,
                          std::vector<Placed>& placed) {
  const EntityView own(world, id);
  const bool limp = own.get<bool>("actorLimp");
  if (limp || own.number("actorRise") > 0) {
    auto pose = limp ? fallenPose(world, id, moves, model, where)
                     : risingPose(world, id, moves, model, where, placed);
    if (!pose) return std::unexpected(pose.error());
    placed = *std::move(pose);
    body.feet = {};
    body.hands = {};
    return {};
  }
  if (ground == nullptr || !own.has("walker")) return {};
  if (auto done = body.feet.step(world, id, *ground, model, where, placed); !done) return done;
  std::vector<std::size_t> busy;
  busy.reserve(posture.reaches.size());
  for (const Reach& reach : posture.reaches) busy.push_back(reach.tip);
  return body.hands.step(world, id, *ground, moves, model, where, busy, placed);
}

Result<void> Figures::follow(const World& world, Probe* ground) {
  if (frame_ == world.frame()) return {};
  // Um salto na partida, ou a volta a uma foto, recomeça os fios do repouso.
  const bool next = frame_ && *frame_ + 1 == world.frame();
  if (!next) bodies_.clear();
  frame_ = world.frame();
  poses_.clear();
  std::map<std::uint32_t, Body> kept;
  const auto wishes = readWishes(world);
  // Quase tudo na cena é imóvel: cada modelo é procurado uma vez só por passo.
  std::unordered_set<std::uint32_t> still;
  const auto models = having(world, "look");
  const std::uint32_t field = models.empty() ? 0 : fieldOf(world, "model");
  for (const EntityId id : models) {
    const auto text = world.read<TextId>(id, field);
    if (still.contains(text.index)) continue;
    const std::string name(world.text(text));
    if (!Library::isFile(name)) {
      still.insert(text.index);
      continue;
    }
    const auto file = library_.model(name);
    if (!file) return std::unexpected(file.error());
    const bool sprite = !(*file)->reels.empty();
    if ((*file)->joints.empty() && !sprite) {
      still.insert(text.index);
      continue;
    }
    const auto acting = readActing(world, id, library_);
    if (!acting) return std::unexpected(acting.error());
    const auto asked = wishes.find(id.slot);
    const Wishes& own = asked != wishes.end() ? asked->second : Wishes{};
    const std::vector<Showing> showing = readShowing(world, id, **file, own, *acting);
    std::optional<Rows> base;
    if (*acting) base = rowsOf((*acting)->base);
    if (sprite) {
      const auto part = readFrame(**file, showing);
      if (!part) return std::unexpected(Error{part.error().message, name});
      if (*acting) {
        // Dois no mesmo plano: um fica sempre na frente do outro, por milímetros, em vez de se misturarem.
        Placed inside = (*acting)->base;
        inside.at.z += static_cast<float>(id.slot % spriteLayers) * 0.002F;
        base = rowsOf(inside);
      }
      poses_.push_back({.id = id, .bones = {}, .base = base, .part = *part});
      continue;
    }
    const auto layers = layersOf(**file, showing);
    if (!layers) return std::unexpected(Error{layers.error().message, name});
    const Whereabouts where = whereIs(world, id);
    const auto posture = readPosture(world, id, **file, own, where);
    if (!posture) return std::unexpected(Error{posture.error().message, name});
    Body body;
    if (const auto known = bodies_.find(id.slot); known != bodies_.end() && known->second.id == id) {
      body = std::move(known->second);
    }
    body.id = id;
    std::vector<Placed> placed = blendLayers(**file, *layers, *posture);
    if (*acting) {
      if (auto done = act(world, id, *(*acting)->moves, **file, where, ground, *posture, body, placed); !done)
        return std::unexpected(Error{done.error().message, name});
    }
    placeHelpers(**file, placed);
    body.strands.step(**file, {.turn = where.placed.turn, .at = where.placed.at * (1 / where.size)}, placed);
    kept.emplace(id.slot, std::move(body));
    poses_.push_back({.id = id, .bones = bonesOf(**file, placed), .base = base});
  }
  bodies_ = std::move(kept);
  return {};
}

}  // namespace adam
