#include "jogo/cameras.hpp"

#include <algorithm>
#include <cmath>
#include <expected>
#include <format>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/error.hpp"
#include "base/math.hpp"
#include "estado/columns.hpp"
#include "estado/probe.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"
#include "estado/world.hpp"

namespace adam {
namespace {

constexpr double stepTime = 1.0 / 60;
constexpr float lensRadius = 0.25F;  // a folga entre a câmera e a parede
constexpr float nearest = 0.4F;      // o mais perto que ela chega de quem segue

// Que parte do caminho se anda em um passo para chegar em lag segundos, mais ou menos.
double share(double lag) { return lag > 0 ? stepTime / (lag + stepTime) : 1; }

Vec3 mixed(Vec3 a, Vec3 b, double t) { return a + (b - a) * static_cast<float>(t); }

// De onde a câmera olha, visto do ponto que ela olha.
Vec3 lookingFrom(double yaw, double pitch) {
  const double flat = cos(pitch);
  return {static_cast<float>(sin(yaw) * flat), static_cast<float>(sin(pitch)),
          static_cast<float>(cos(yaw) * flat)};
}

Vec3 eachAxis(Vec3 a, Vec3 b, auto join) { return {join(a.x, b.x), join(a.y, b.y), join(a.z, b.z)}; }

struct Shot {
  Vec3 eye, toward;
  double lens = 40, span = 10;
};

class Camera {
 public:
  Camera(World& world, Probe& probe, EntityId id) : world_(world), probe_(probe), own_(world, id) {}

  Result<Shot> step() {
    const std::string_view style = own_.text("cameraStyle");
    const bool behind = style == "behind";
    if (!behind && style != "side" && style != "still") {
      return std::unexpected(
          Error{std::format("cameraStyle é side, behind ou still; recebeu “{}”", std::string(style))});
    }
    const bool fresh = !own_.get<bool>("filmReady");
    own_.set("filmReady", true);
    const auto filmed = own_.get<EntityId>("filmed");
    const bool someone = world_.alive(filmed) && EntityFields(world_, filmed).has("place");
    if (someone) follow(EntityFields(world_, filmed), fresh, behind);
    Shot shot{
        .toward = own_.vector("filmFocus"), .lens = own_.number("filmLens"), .span = own_.number("filmSpan")};
    if (style == "still") {
      shot.eye = own_.vector("at");
      if (!someone) shot.toward = shot.eye + quatFrom(own_.vector("turn")) * Vec3{0, 0, -1};
      return shot;
    }
    const Vec3 from = lookingFrom(own_.number("filmYaw"), own_.number("filmPitch"));
    const double back = std::max(own_.number("filmBack"), 0.0);
    double near = back;
    if (behind && someone && back > 0) {
      const auto free = freeWay(filmed, shot.toward, from, static_cast<float>(back));
      if (!free) return std::unexpected(free.error());
      // Diante de uma parede, chega na hora; de volta ao aberto, afasta-se aos poucos.
      const double before = fresh ? back : own_.number("filmNear");
      near = *free < before ? *free : before + ((*free - before) * share(0.35));
    }
    own_.set("filmNear", near);
    shot.eye = shot.toward + from * static_cast<float>(near);
    if (near <= 0) shot.toward = shot.eye - from;
    own_.set("at", shot.eye);
    return shot;
  }

 private:
  void follow(const EntityFields& filmed, bool fresh, bool behind) {
    const bool moves = filmed.has("body");
    const Vec3 speed = moves ? filmed.vector("speed") : Vec3{};
    const Vec3 at = filmed.vector("at") - Vec3{0, static_cast<float>(stairs(filmed, fresh)), 0};
    const Vec3 goal = at + own_.vector("filmOffset") + speed * static_cast<float>(own_.number("filmLead"));
    const Vec3 room = own_.vector("filmRoom") * 0.5F;
    Vec3 focus = fresh ? goal : own_.vector("filmFocus");
    // Dentro da folga, ela não se mexe; fora, vai até a beirada.
    const Vec3 slack = eachAxis(goal - focus, room, [](float off, float free) {
      return off - std::clamp(off, -std::abs(free), std::abs(free));
    });
    focus = focus + slack * static_cast<float>(fresh ? 1 : share(own_.number("filmLag")));
    const Vec3 low = own_.vector("filmMin");
    const Vec3 high = own_.vector("filmMax");
    if (low != high) {
      focus = eachAxis(focus, low, [](float a, float b) { return std::max(a, b); });
      focus = eachAxis(focus, high, [](float a, float b) { return std::min(a, b); });
    }
    own_.set("filmFocus", focus);
    const double swing = own_.number("filmSwing");
    const float pace = length({speed.x, 0, speed.z});
    if (!behind || swing <= 0 || pace < 0.5F) return;
    const double yaw = own_.number("filmYaw");
    const double wanted = atan2(-speed.x, -speed.z);
    double off = std::remainder(wanted - yaw, 2 * std::numbers::pi);
    // Quem vem na direção dela não a faz dar a volta de repente.
    if (std::abs(off) > 2.4) off = 0;
    own_.set("filmYaw", yaw + (off * share(1 / swing)));
  }

  // Quem anda sobe um degrau de uma vez, e a câmera o sobe aos poucos. Devolve quanto ainda falta.
  double stairs(const EntityFields& filmed, bool fresh) {
    if (!filmed.has("walker")) return 0;
    const auto high = static_cast<double>(filmed.vector("at").y);
    const bool stands = filmed.get<bool>("grounded");
    double left = own_.number("filmStep") * (1 - share(0.08));
    if (!fresh && stands && own_.get<bool>("filmStood")) {
      // O que a rampa e o chão que anda explicam não é degrau.
      const Vec3 normal = filmed.vector("groundNormal");
      const Vec3 speed = filmed.vector("speed");
      const auto ground = filmed.get<EntityId>("ground");
      const EntityFields floor(world_, ground);
      const float ride = world_.alive(ground) && floor.has("body") ? floor.vector("speed").y : 0;
      const float slope = normal.y > 0.1F ? -((normal.x * speed.x) + (normal.z * speed.z)) / normal.y : 0.0F;
      const double jump = high - own_.number("filmHigh") - (static_cast<double>(ride + slope) * stepTime);
      if (std::abs(jump) > 0.02 && std::abs(jump) <= filmed.number("stepUp") + 0.05) left += jump;
    }
    if (std::abs(left) < 1e-4) left = 0;
    own_.set("filmStep", left);
    own_.set("filmHigh", high);
    own_.set("filmStood", stands);
    return left;
  }

  // Até onde a câmera pode recuar sem entrar em uma parede. Só conta o que não cai nem é empurrado.
  Result<double> freeWay(EntityId filmed, Vec3 focus, Vec3 from, float back) {
    const auto found = probe_.along({.from = focus,
                                     .to = focus + from * back,
                                     .radius = lensRadius,
                                     .choice = {.skip = filmed, .groups = {}}});
    if (!found) return std::unexpected(found.error());
    for (const Finding& hit : *found) {
      const EntityFields body(world_, hit.entity);
      if (body.text("kind") == "dynamic" || body.has("walker")) continue;
      return std::max(hit.distance, std::min(nearest, back));
    }
    return back;
  }

  World& world_;
  Probe& probe_;
  EntityFields own_;
};

// Sorteio nenhum: o tremor é uma soma de ondas do número do quadro.
Vec3 tremble(double frame) {
  const auto wave = [&](double a, double b) {
    return static_cast<float>((sin(frame * a) + sin((frame * b) + 1.7)) / 2);
  };
  return {wave(1.13, 0.71), wave(0.97, 1.31), 0};
}

Shot blended(EntityFields& state, const Shot& now) {
  const double left = state.number("blendLeft");
  const double whole = state.number("filmBlend");
  if (left <= 0 || whole <= 0) return now;
  const double t = 1 - std::min(left / whole, 1.0);
  const double soft = t * t * (3 - (2 * t));
  const auto between = [&](std::string_view old, double fresh) {
    const double was = state.number(old);
    return was + ((fresh - was) * soft);
  };
  state.set("blendLeft", left - stepTime);
  return {.eye = mixed(state.vector("blendEye"), now.eye, soft),
          .toward = mixed(state.vector("blendToward"), now.toward, soft),
          // Com e sem perspectiva não se misturam.
          .lens = state.number("blendLens") > 0 && now.lens > 0 ? between("blendLens", now.lens) : now.lens,
          .span = between("blendSpan", now.span)};
}

}  // namespace

Result<void> stepCameras(World& world, Probe& probe) {
  std::vector<EntityId> list;
  world.each(World::bit(engineComponent(world, "camera")), list);
  EntityFields state(world, world.state());
  const auto filming = state.get<EntityId>("filming");
  std::optional<Shot> shot;
  for (const EntityId id : list) {
    const auto seen = Camera(world, probe, id).step();
    if (!seen) return std::unexpected(seen.error());
    if (id == filming) shot = *seen;
  }
  if (!shot) return {};
  if (const auto was = state.get<EntityId>("filmWas"); was != filming) {
    // A troca parte do que se via, mesmo no meio de outra.
    const bool first = was == EntityId{};
    state.set("filmWas", filming);
    state.set("blendLeft", first ? 0.0 : state.number("filmBlend"));
    for (const auto& [old, field] : {std::pair{"blendEye", "eye"}, {"blendToward", "toward"}})
      state.set(old, state.vector(field));
    for (const auto& [old, field] : {std::pair{"blendLens", "lens"}, {"blendSpan", "span"}})
      state.set(old, state.number(field));
  }
  Shot seen = blended(state, *shot);
  if (const double shake = std::clamp(state.number("shake"), 0.0, 1.0); shake > 0) {
    const Vec3 ahead = normalized(seen.toward - seen.eye);
    const Vec3 right = normalized(cross(ahead, {0, 1, 0}));
    const Vec3 way = tremble(static_cast<double>(world.frame()));
    const Vec3 off = (right * way.x + cross(right, ahead) * way.y) *
                     static_cast<float>(shake * shake * state.number("shakeSize"));
    seen.eye = seen.eye + off;
    seen.toward = seen.toward + off;
    const double fade = state.number("shakeFade");
    state.set("shake", fade > 0 ? std::max(shake - (stepTime / fade), 0.0) : 0.0);
  }
  state.set("eye", seen.eye);
  state.set("toward", seen.toward);
  state.set("lens", seen.lens);
  state.set("span", seen.span);
  return {};
}

}  // namespace adam
