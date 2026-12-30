#include "jogo/actors.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <expected>
#include <format>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "animacao/pose.hpp"
#include "base/error.hpp"
#include "base/math.hpp"
#include "estado/columns.hpp"
#include "estado/model.hpp"
#include "estado/moves.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"
#include "estado/world.hpp"
#include "jogo/library.hpp"

namespace adam {
namespace {

constexpr double stepTime = 1.0 / 60;
constexpr double grace = 0.1;  // segundos sem chão antes de ele parecer no ar: um degrau não é uma queda
constexpr double hardLanding = 0.2;  // e quantos no ar para o pouso aparecer
constexpr double fastest = 1.8;      // quantas vezes mais depressa um movimento aceita passar

double share(double lag) { return stepTime / (lag + stepTime); }

// De um valor a outro, no máximo o passo que leva blend segundos de 0 a 1.
double toward(double from, double to, double blend) {
  const double most = blend > 0 ? stepTime / blend : 1;
  return from + std::clamp(to - from, -most, most);
}

bool isSprite(const ModelFile& model) { return !model.reels.empty(); }

// Os dois movimentos do chão entre os quais uma velocidade está, e quanto do segundo.
struct Gait {
  std::size_t slow = 0, quick = 0;
  double part = 0;
};

Gait gaitAt(const Moves& moves, double pace, bool sprite) {
  const auto& ground = moves.ground;
  Gait out;
  while (out.slow + 1 < ground.size() && static_cast<double>(ground[out.slow + 1].speed) <= pace) ++out.slow;
  out.quick = std::min(out.slow + 1, ground.size() - 1);
  if (out.quick == out.slow) return out;
  const double from = ground[out.slow].speed;
  out.part = std::max(pace - from, 0.0) / (ground[out.quick].speed - from);
  if (!sprite) return out;
  // Desenhos não se misturam: vale o mais perto. De parado, qualquer passo já é andar.
  out.part = out.part > (from == 0 ? 0.15 : 0.5) ? 1 : 0;
  return out;
}

class Actor {
 public:
  Actor(World& world, EntityId id, const Moves& moves, const ModelFile& model)
      : own_(world, id), moves_(moves), model_(model), sprite_(isSprite(model)) {
    blend_ = sprite_ ? 0 : static_cast<double>(moves.blend);
  }

  Result<void> step() {
    const bool fresh = !own_.get<bool>("actorReady");
    own_.set("actorReady", true);
    if (own_.has("body")) {
      speed_ = own_.vector("speed");
      flat_ = own_.get<bool>("flat");
    }
    walks_ = own_.has("walker");
    // Em cima de algo que anda, speed já é só o que ele anda por conta própria.
    const Vec3 across = walks_ || !flat_ ? Vec3{speed_.x, 0, speed_.z} : speed_;
    face(across, fresh);
    const double pace = length(across);
    const double before = own_.number("actorPace");
    pace_ = fresh ? pace : before + ((pace - before) * share(sprite_ ? 0.03 : 0.08));
    own_.set("actorPace", pace_);
    slant(across);
    if (auto done = stride(); !done) return done;
    if (auto done = air(); !done) return done;
    return act();
  }

 private:
  Result<double> clip(const std::string& name) const {
    const auto found = lengthOf(model_, name);
    if (!found) return std::unexpected(Error{std::format("não há um movimento chamado “{}”", name)});
    return std::max(*found, stepTime);
  }

  // Vira o modelo, e não o corpo: um corpo em pé não gira.
  void face(Vec3 across, bool fresh) {
    const Vec3 asked = own_.vector("actorFacing");
    const Vec3 way = length(asked) > 0 ? asked : across;
    const double yaw = own_.number("actorYaw");
    if (sprite_ || flat_) {
      // De perfil. Um .glb olha para +z, e dá a volta pelo lado da câmera; um sprite é desenhado para +x.
      const double side = sprite_ ? 0 : std::numbers::pi / 2;
      const double other = sprite_ ? std::numbers::pi : -std::numbers::pi / 2;
      double goal = fresh ? side : own_.number("actorSide");
      if (std::abs(way.x) > 0.1F) goal = way.x > 0 ? side : other;
      own_.set("actorSide", goal);
      own_.set("actorYaw", fresh || sprite_ ? goal : yaw + ((goal - yaw) * turning()));
      return;
    }
    if (length({way.x, 0, way.z}) < 0.2F) return;
    const double goal = atan2(way.x, way.z);
    const double off = std::remainder(goal - yaw, 2 * std::numbers::pi);
    own_.set("actorYaw", fresh ? goal : std::remainder(yaw + (off * turning()), 2 * std::numbers::pi));
  }
  // Quem olha para um lado e anda para outro: as pernas se viram até onde ele vai, e além de um quarto de
  // volta ele anda de costas.
  void slant(Vec3 across) {
    const bool looks = length(own_.vector("actorFacing")) > 0;
    bool back = false;
    double goal = 0;
    if (looks && pace_ > 0.3 && length(across) > 0.1F) {
      const bool was = own_.get<bool>("actorBack");
      if (sprite_ || flat_) {
        const double side = own_.number("actorSide");
        const bool right = sprite_ ? side == 0 : side > 0;
        back = std::abs(across.x) > 0.1F ? right != (across.x > 0) : was;
      } else {
        goal = std::remainder(atan2(across.x, across.z) - own_.number("actorYaw"), 2 * std::numbers::pi);
        // Uma folga em volta do quarto de volta, para ele não hesitar entre os dois.
        back = std::abs(goal) > (was ? 1.4 : 1.8);
        if (back) goal = std::remainder(goal - std::numbers::pi, 2 * std::numbers::pi);
      }
    }
    own_.set("actorBack", back);
    const double now = own_.number("actorSlant");
    own_.set("actorSlant", std::abs(goal - now) < 1e-4 ? goal : now + ((goal - now) * share(0.08)));
  }

  [[nodiscard]] double turning() const {
    return moves_.turning > 0 ? share(1 / static_cast<double>(moves_.turning)) : 1;
  }

  // Andar e correr passam pela mesma parte da passada ao mesmo tempo, e o pé anda o que o corpo anda.
  Result<void> stride() {
    const Gait gait = gaitAt(moves_, pace_, sprite_);
    double reach = 0;  // quantos metros dura uma passada
    double time = 0;
    for (const auto& [index, weight] : {std::pair{gait.slow, 1 - gait.part}, {gait.quick, gait.part}}) {
      const GroundMove& move = moves_.ground[index];
      const auto lasts = clip(move.clip);
      if (!lasts) return std::unexpected(lasts.error());
      if (move.speed <= 0 || weight <= 0) continue;
      reach += weight * static_cast<double>(move.speed) * *lasts;
      time += weight * *lasts;
    }
    if (reach <= 0) return {};
    const double turns = std::min(pace_ * stepTime / reach, fastest * stepTime / std::max(time, stepTime));
    const double stride = own_.number("actorStride") + (own_.get<bool>("actorBack") ? -turns : turns);
    own_.set("actorStride", stride - std::floor(stride));
    return {};
  }

  Result<void> air() {
    for (const std::string* name : {&moves_.rise, &moves_.fall, &moves_.land}) {
      if (name->empty()) continue;
      if (const auto known = clip(*name); !known) return std::unexpected(known.error());
    }
    const double away = walks_ ? own_.number("offGround") : 0;
    const double before = own_.number("actorAirTime");
    const bool up = away > 0 && (away > grace || speed_.y > 1);
    own_.set("actorAirTime", away);
    own_.set("actorAir", toward(own_.number("actorAir"), up ? 1 : 0, blend_ * 0.6));
    // No alto do salto ele já se prepara para descer.
    own_.set("actorFall", toward(up ? own_.number("actorFall") : 0, speed_.y > 0.5F ? 0 : 1, blend_));
    double land = own_.number("actorLand");
    if (up) land = -1;
    if (away == 0 && before > hardLanding)
      land = 0;
    else if (land >= 0)
      land += stepTime;
    if (land >= 0 && (moves_.land.empty() || land >= *clip(moves_.land))) land = -1;
    own_.set("actorLand", land);
    return {};
  }

  // O que as regras pediram em plays: entra, corre e sai sozinho.
  Result<void> act() {
    const std::string wanted(own_.text("plays"));
    const std::string doing(own_.text("actorDoing"));
    if (wanted != doing) {
      if (!wanted.empty() && !moves_.deeds.contains(wanted))
        return std::unexpected(Error{std::format("plays não tem “{}”", wanted)});
      if (!doing.empty()) {
        own_.setText("actorWas", doing);
        own_.set("actorWasTime", own_.number("playTime"));
        own_.set("actorWasPlay", own_.number("actorPlay"));
      }
      own_.setText("actorDoing", wanted);
      own_.set("playTime", 0.0);
      own_.set("actorPlay", blend_ > 0 ? 0.0 : 1.0);
    } else if (!doing.empty()) {
      const Deed& deed = moves_.deeds.find(doing)->second;
      const auto lasts = clip(deed.clip);
      if (!lasts) return std::unexpected(lasts.error());
      own_.set("playTime", own_.number("playTime") + stepTime);
      own_.set("actorPlay", toward(own_.number("actorPlay"), 1, blend_));
      // Começa a sair antes do fim, para não parar no último quadro.
      if (!deed.loops && own_.number("playTime") >= *lasts - (blend_ / 2)) own_.setText("plays", "");
    }
    if (!own_.text("actorWas").empty()) {
      own_.set("actorWasTime", own_.number("actorWasTime") + stepTime);
      const double left = toward(own_.number("actorWasPlay"), 0, blend_);
      own_.set("actorWasPlay", left);
      if (left <= 0) own_.setText("actorWas", "");
    }
    return {};
  }

  EntityFields own_;
  const Moves& moves_;
  const ModelFile& model_;
  bool sprite_, walks_ = false, flat_ = false;
  double blend_ = 0, pace_ = 0;
  Vec3 speed_;
};

void addShowing(std::vector<Showing>& out, Showing next) {
  if (next.weight > 0 && !next.clip.empty()) out.push_back(std::move(next));
}

}  // namespace

Error unknownClip(const std::string& name) { return {std::format("não há um movimento chamado “{}”", name)}; }

Result<std::size_t> jointIn(const ModelFile& model, const std::string& name) {
  const auto joint = std::ranges::find(model.joints, name, &Joint::name);
  if (joint == model.joints.end())
    return std::unexpected(Error{std::format("não há um osso chamado “{}”", name)});
  return static_cast<std::size_t>(joint - model.joints.begin());
}

Result<std::vector<Layer>> layersOf(const ModelFile& model, const std::vector<Showing>& showing) {
  std::vector<Layer> out;
  for (const Showing& one : showing) {
    const auto clip = std::ranges::find(model.clips, one.clip, &Clip::name);
    if (clip == model.clips.end()) return std::unexpected(unknownClip(one.clip));
    Layer layer{.clip = &*clip, .moment = one.moment, .weight = one.weight, .loops = one.loops};
    if (!one.above.empty()) {
      const auto joint = jointIn(model, one.above);
      if (!joint) return std::unexpected(joint.error());
      layer.above = *joint;
    }
    out.push_back(layer);
  }
  return out;
}

std::optional<double> lengthOf(const ModelFile& model, std::string_view clip) {
  if (const auto reel = std::ranges::find(model.reels, clip, &Reel::name); reel != model.reels.end())
    return static_cast<double>(reel->count) / static_cast<double>(reel->rate);
  if (const auto bones = std::ranges::find(model.clips, clip, &Clip::name); bones != model.clips.end())
    return static_cast<double>(bones->frames - 1) / static_cast<double>(Clip::rate);
  return std::nullopt;
}

Result<void> stepActors(World& world, Library& library) {
  std::vector<EntityId> list;
  world.each(World::bit(engineComponent(world, "actor")) | World::bit(engineComponent(world, "look")), list);
  for (const EntityId id : list) {
    const EntityFields own(world, id);
    if (own.get<bool>("actorLimp")) continue;  // quem caiu não anda
    const std::string name(own.text("model"));
    if (!Library::isFile(name))
      return std::unexpected(
          Error{std::format("actor pede um look com um .glb ou .sprite.luau, e não “{}”", name)});
    const auto model = library.model(name);
    if (!model) return std::unexpected(model.error());
    const auto moves = library.moves(std::string(own.text("actorMoves")));
    if (!moves) return std::unexpected(moves.error());
    if (auto done = Actor(world, id, **moves, **model).step(); !done)
      return std::unexpected(Error{done.error().message, name});
  }
  return {};
}

std::vector<Showing> showingOf(const World& world, EntityId id, const Moves& moves, const ModelFile& model) {
  const EntityView own(world, id);
  const bool sprite = isSprite(model);
  const double pace = own.number("actorPace");
  const double air = own.number("actorAir");
  std::vector<Showing> out;
  // De quem está por cima para quem está por baixo: cada um deixa para o seguinte o que não cobre.
  double left = 1;
  std::vector<Showing> upper;
  const auto deed = [&](std::string_view name, double time, double weight) {
    const auto found = moves.deeds.find(name);
    if (found == moves.deeds.end()) return;
    const Deed& own = found->second;
    const bool whole = own.above.empty() || sprite;
    addShowing(whole ? out : upper, {.clip = own.clip,
                                     .moment = time,
                                     .weight = static_cast<float>(whole ? left * weight : weight),
                                     .loops = own.loops,
                                     .above = whole ? std::string() : own.above});
    if (whole) left *= 1 - weight;
  };
  deed(own.text("actorDoing"), own.number("playTime"), own.number("actorPlay"));
  deed(own.text("actorWas"), own.number("actorWasTime"), own.number("actorWasPlay"));
  const double land = own.number("actorLand");
  if (const auto lasts = lengthOf(model, moves.land); lasts && land >= 0) {
    // Quem pousa correndo segue correndo.
    const double calm = std::clamp(1 - (pace / std::max<double>(moves.ground.back().speed, 0.1)), 0.0, 1.0);
    const double fades = std::clamp((*lasts - land) / std::max<double>(moves.blend, 0.01), 0.0, 1.0);
    const double weight = sprite ? (calm > 0.7 ? 1 : 0) : calm * fades;
    addShowing(out, {.clip = moves.land, .moment = land, .weight = static_cast<float>(left * weight)});
    left *= 1 - weight;
  }
  if (air > 0 && !(moves.rise.empty() && moves.fall.empty())) {
    const double fall = moves.rise.empty() ? 1 : moves.fall.empty() ? 0 : own.number("actorFall");
    const double time = own.number("actorAirTime");
    addShowing(
        out,
        {.clip = moves.fall, .moment = time, .weight = static_cast<float>(left * air * fall), .loops = true});
    addShowing(out,
               {.clip = moves.rise, .moment = time, .weight = static_cast<float>(left * air * (1 - fall))});
    left *= 1 - air;
  }
  const Gait gait = gaitAt(moves, pace, sprite);
  const double stride = own.number("actorStride");
  // Parado, cada um respira no seu tempo.
  const double idle = (static_cast<double>(world.frame()) * stepTime) + (id.slot * 0.37);
  for (const auto& [index, weight] : {std::pair{gait.slow, 1 - gait.part}, {gait.quick, gait.part}}) {
    const GroundMove& move = moves.ground[index];
    const double lasts = lengthOf(model, move.clip).value_or(0);
    addShowing(out, {.clip = move.clip,
                     .moment = move.speed > 0 ? stride * lasts : idle,
                     .weight = static_cast<float>(left * weight),
                     .loops = true});
  }
  // Os de cima vêm no fim, com o mais novo por último: ele cobre o anterior.
  out.insert(out.end(), upper.rbegin(), upper.rend());
  return out;
}

Placed standing(const World& world, EntityId id) {
  const EntityView own(world, id);
  const double yaw = own.number("actorYaw");
  Placed out{.turn = quatFrom({0, static_cast<float>(yaw), 0}), .at = {}};
  if (!own.has("body")) return out;
  const Vec3 size = own.vector("size");
  const float tall = own.text("shape") == "sphere" ? size.x : size.y;
  const float scale = own.vector("scale").y;
  out.at.y = -tall / 2 / (scale > 0 ? scale : 1);
  return out;
}

Whereabouts whereIs(const World& world, EntityId id) {
  const EntityView own(world, id);
  const float scale = own.vector("scale").y;
  Whereabouts out{.placed = {.turn = quatFrom(own.vector("turn")), .at = own.vector("at")},
                  .size = scale > 0 ? scale : 1};
  if (!own.has("actor")) return out;
  const Placed base = standing(world, id);
  out.placed = out.placed * Placed{.turn = base.turn, .at = base.at * out.size};
  return out;
}

}  // namespace adam
