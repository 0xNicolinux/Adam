#include "jogo/travels.hpp"

#include <algorithm>
#include <cmath>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/error.hpp"
#include "estado/columns.hpp"
#include "estado/probe.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"
#include "estado/world.hpp"

namespace adam {
namespace {

constexpr float stepTime = 1.0F / 60;
constexpr double between =
    20;  // de quantos em quantos passos ele olha o caminho de novo; sem saída, três vezes isso
constexpr float reached = 0.12F;       // a que distância uma parada conta como alcançada
constexpr float personalSpace = 1.2F;  // e a que distância dois deles se desviam, além dos corpos
constexpr float queueGap = 0.25F;      // quanto sobra entre dois em uma fila
constexpr float meeting = 3;           // a que distância dois que vêm de frente decidem quem cede
constexpr float passing = 0.25F;       // a folga de quem passa ao lado de quem cedeu

Vec3 level(Vec3 v) { return {v.x, 0, v.z}; }

float radiusOf(const EntityFields& body) {
  const Vec3 size = body.vector("size");
  return (body.text("shape") == "box" ? std::max(size.x, size.z) : size.x) / 2;
}

// Alguém a caminho, como está neste passo.
struct Mover {
  EntityId id;
  Vec3 at, speed, goal;
  float radius = 0;
  bool done = false;  // já chegou, e a um lugar, não a alguém
};

// O caminho de um lugar até uma plataforma, no plano; em y, o que falta até o alto dela.
Vec3 toDeck(Vec3 feet, Vec3 top, Vec3 size, float inside) {
  const auto along = [&](float at, float middle, float wide) {
    const float half = std::max((wide / 2) - inside, 0.0F);
    return std::clamp(at, middle - half, middle + half) - at;
  };
  return {along(feet.x, top.x, size.x), top.y - feet.y, along(feet.z, top.z, size.z)};
}

class Traveller {
 public:
  Traveller(World& world, Probe& probe, const Mover& mover, const std::vector<Mover>& all,
            const std::vector<Crossing>& ferries)
      : probe_(probe),
        world_(world),
        own_(world, mover.id),
        others_(all),
        ferries_(ferries),
        at_(mover.at),
        radius_(mover.radius),
        walks_(own_.has("walker")),
        flat_(own_.get<bool>("flat")),
        pace_(static_cast<float>(std::max(own_.number("goSpeed"), 0.0))) {
    const Vec3 size = own_.vector("size");
    const std::string_view shape = own_.text("shape");
    height_ = shape == "sphere" ? size.x : size.y;
  }

  Result<void> step() {
    const auto after = own_.get<EntityId>("goAfter");
    if (after != EntityId{} && !(world_.alive(after) && EntityFields(world_, after).has("place"))) {
      stop();  // perdeu quem seguia
      return {};
    }
    const Vec3 goal = after != EntityId{} ? EntityFields(world_, after).vector("at") : own_.vector("goTo");
    const bool grounded = !walks_ || own_.get<bool>("grounded");
    if (grounded && own_.number("goLeap") != 0) {
      // Pousou, ou nem saiu do chão porque algo o segurou: o caminho recomeça daqui.
      own_.set("goLeap", 0.0);
      own_.set("goWait", 0.0);
    }
    if (!grounded) {
      if (own_.number("goLeap") != 0) fly();
      return {};
    }
    const Vec3 away = goal - at_;
    float far = walks_ ? length(level(away)) : length(away);
    if (after != EntityId{} && EntityFields(world_, after).has("body"))
      far -= radius_ + radiusOf(EntityFields(world_, after));
    const bool near =
        far <= static_cast<float>(own_.number("goNear")) || (after == EntityId{} && isTaken(goal));
    if (near && std::abs(away.y) < std::max(height_, 1.0F)) {
      stop();
      own_.set("goDone", true);
      return {};
    }
    own_.set("goDone", false);
    if (own_.get<EntityId>("goFerry") != EntityId{} && ride()) return {};
    if (walks_ && !flat_) {
      if (auto done = meet(); !done) return done;
      if (own_.get<EntityId>("goYield") != EntityId{}) return makeWay();
    }
    return advance(goal);
  }

 private:
  // Olha o caminho quando é hora e anda por ele.
  Result<void> advance(Vec3 goal) {
    const double wait = own_.number("goWait") - 1;
    own_.set("goWait", wait);
    const Vec3 left = own_.vector("goNext") - at_;
    if (wait <= 0 || length(walks_ ? level(left) : left) < reached) {
      if (auto done = look(goal); !done) return done;
    }
    if (own_.number("goLeap") == 0 && own_.get<EntityId>("goFerry") == EntityId{})
      walk(own_.vector("goNext"));
    return {};
  }

  // Para que lado ele quer ir agora.
  [[nodiscard]] Vec3 wanted() const { return normalized(level(own_.vector("goNext") - at_)); }

  // A que distância está a primeira coisa que não anda por conta própria. Vazio se não há nada.
  [[nodiscard]] std::optional<float> solidIn(Vec3 from, Vec3 to) const {
    const auto found = probe_.along({.from = from, .to = to, .choice = {}});
    if (!found) return std::nullopt;
    for (const Finding& body : *found) {
      if (!EntityFields(world_, body.entity).has("travel")) return body.distance;
    }
    return std::nullopt;
  }
  // Quanto há livre daqui para um lado, até most: até uma parede ou a beira do chão.
  [[nodiscard]] float freeTo(Vec3 from, Vec3 way, float most) const {
    const float free = solidIn(from, from + way * most).value_or(most);
    const float deep = (height_ / 2) + static_cast<float>(own_.number("stepUp")) + 0.1F;
    constexpr float pace = 0.2F;
    for (int i = 1; static_cast<float>(i) * pace <= free; ++i) {
      const float far = static_cast<float>(i) * pace;
      const Vec3 over = from + way * far;
      if (!solidIn(over, over - Vec3{0, deep, 0})) return far - pace;
    }
    return free;
  }
  // Dois lado a lado não cabem em algum ponto entre os dois?
  [[nodiscard]] bool isTight(const Mover& other) const {
    const Vec3 gap = level(other.at - at_);
    const Vec3 right = normalized(cross(normalized(gap), {0, 1, 0}));
    const float need = 2 * (radius_ + other.radius) + passing;
    for (const float part : {0.0F, 0.5F, 1.0F}) {
      const Vec3 at = at_ + gap * part;
      if (freeTo(at, right, need) + freeTo(at, right * -1, need) < need) return true;
    }
    return false;
  }

  // O primeiro lugar, no caminho de quem vem, em que ele sai da frente; e quanto tem de recuar até lá.
  struct Nook {
    Vec3 at;
    float far = 0;
  };
  [[nodiscard]] Result<std::optional<Nook>> nookFor(const Mover& other) const {
    const EntityFields theirs(world_, other.id);
    const auto after = theirs.get<EntityId>("goAfter");
    Errand errand =
        errandTo(after != EntityId{} && world_.alive(after) ? EntityFields(world_, after).vector("at")
                                                            : theirs.vector("goTo"));
    errand.jump = errand.drop = 0;
    errand.ferries.clear();
    const auto route = probe_.way(errand);
    if (!route) return std::unexpected(route.error());
    constexpr float most = 30, pace = 0.4F;
    const float beside = radius_ + other.radius + passing;
    // Já está fora do caminho dele.
    const Vec3 coming = normalized(level(theirs.vector("goNext") - other.at));
    if (std::abs(dot(level(at_ - other.at), cross(coming, {0, 1, 0}))) > beside - 0.1F && !isClaimed(at_)) {
      return Nook{.at = at_, .far = 0};
    }
    Vec3 from = at_;
    float walked = 0;
    for (const Stop& stop : route->stops) {
      const Vec3 to = stop.at + Vec3{0, height_ / 2, 0};
      const Vec3 leg = to - from;
      const Vec3 right = normalized(cross(normalized(level(leg)), {0, 1, 0}));
      for (int i = 0; static_cast<float>(i) * pace <= std::min(length(leg), most - walked); ++i) {
        const float along = static_cast<float>(i) * pace;
        const Vec3 at = from + normalized(leg) * along;
        for (const float side : {1.0F, -1.0F}) {
          const Vec3 spot = at + right * (side * beside);
          if (freeTo(at, right * side, beside + radius_) < beside + radius_ - 0.01F) continue;
          if (!isClaimed(spot)) return Nook{.at = spot, .far = walked + along};
        }
      }
      walked += length(leg);
      from = to;
    }
    return std::nullopt;
  }
  // Um vão entre os dois, se ele chega lá bem antes do outro.
  [[nodiscard]] std::optional<Nook> nookAhead(const Mover& other) const {
    const Vec3 gap = level(other.at - at_);
    const Vec3 way = normalized(gap);
    const Vec3 right = normalized(cross(way, {0, 1, 0}));
    const float beside = radius_ + other.radius + passing;
    for (int i = 0; static_cast<float>(i) * 0.2F < (length(gap) / 2) - radius_; ++i) {
      const float along = static_cast<float>(i) * 0.2F;
      for (const float side : {1.0F, -1.0F}) {
        const Vec3 at = at_ + way * along;
        const Vec3 spot = at + right * (side * beside);
        const auto fits = [&](float aside) {
          return freeTo(at + way * aside, right * side, beside + radius_) >= beside + radius_ - 0.01F;
        };
        if (fits(0) && fits(radius_) && fits(-radius_) && !isClaimed(spot))
          return Nook{.at = spot, .far = along};
      }
    }
    return std::nullopt;
  }
  [[nodiscard]] Result<std::optional<Nook>> bestNook(const Mover& other) const {
    auto back = nookFor(other);
    if (!back) return back;
    const auto front = nookAhead(other);
    if (front && (!*back || front->far < (*back)->far)) return front;
    return back;
  }
  // Outro que também cede já espera ali?
  [[nodiscard]] bool isClaimed(Vec3 spot) const {
    return std::ranges::any_of(others_, [&](const Mover& other) {
      const EntityFields theirs(world_, other.id);
      return other.id != own_.id() && theirs.get<EntityId>("goYield") != EntityId{} &&
             length(level(theirs.vector("goNook") - spot)) < radius_ + other.radius + 0.05F;
    });
  }

  // Alguém vem de frente e os dois não cabem: cede quem tem de recuar menos.
  Result<void> meet() {
    if (own_.get<EntityId>("goYield") != EntityId{}) return {};
    const Vec3 heading = wanted();
    for (const Mover& other : others_) {
      const Vec3 away = level(other.at - at_);
      const float far = length(away);
      if (other.id == own_.id() || other.done || std::abs(other.at.y - at_.y) > height_) continue;
      if (far - radius_ - other.radius > meeting || dot(away, heading) < 0.2F * far) continue;
      Traveller them(world_, probe_, other, others_, ferries_);
      if (!them.walks_ || them.flat_) continue;
      const auto theirs = them.own_.get<EntityId>("goYield");
      if (theirs == own_.id()) continue;
      const Vec3 coming =
          theirs == EntityId{} ? them.wanted() : normalized(level(them.own_.vector("goNook") - other.at));
      if (dot(coming, away) > -0.2F * far || !isTight(other)) continue;
      // Ele já recua para outro passar: quem está atrás recua junto.
      const auto first = std::ranges::find(others_, theirs, &Mover::id);
      const bool joins = theirs != EntityId{} && first != others_.end();
      const Mover& passes = joins ? *first : other;
      const auto mine = joins ? nookFor(passes) : bestNook(passes);
      if (!mine) return std::unexpected(mine.error());
      if (!joins) {
        const auto yours = them.bestNook({.id = own_.id(), .at = at_, .radius = radius_});
        if (!yours) return std::unexpected(yours.error());
        const bool theyYield = *yours && (!*mine || (*yours)->far < (*mine)->far ||
                                          ((*yours)->far == (*mine)->far && other.id.slot > own_.id().slot));
        if (theyYield) {
          them.yield(own_.id(), (*yours)->at);
          return {};
        }
      }
      yield(passes.id, *mine ? (*mine)->at : at_);  // sem ter aonde ir, espera onde está
      return {};
    }
    return {};
  }
  void yield(EntityId to, Vec3 nook) {
    own_.set("goYield", to);
    own_.set("goNook", nook);
    own_.set("goWait", 0.0);
  }

  // Vai para onde cabe e fica lá até o outro passar.
  Result<void> makeWay() {
    const auto passes = std::ranges::find(others_, own_.get<EntityId>("goYield"), &Mover::id);
    bool over = passes == others_.end() || passes->done;
    if (!over) {
      const Vec3 away = level(at_ - passes->at);
      const Vec3 theirs = level(EntityFields(world_, passes->id).vector("goNext") - passes->at);
      const float clear = radius_ + passes->radius;
      over = length(away) > (2 * meeting) + clear || dot(away, normalized(theirs)) < -clear;
    }
    if (over) {
      yield(EntityId{}, {});
      hold();
      return {};
    }
    const Vec3 nook = own_.vector("goNook");
    if (length(level(nook - at_)) < 0.15F) {
      hold();
      return {};
    }
    return advance(nook);
  }

  // Outro já chegou lá e está encostado nele: não adianta empurrar.
  [[nodiscard]] bool isTaken(Vec3 goal) const {
    return std::ranges::any_of(others_, [&](const Mover& other) {
      return other.id != own_.id() && other.done && length(other.goal - goal) < 0.1F &&
             length(other.at - at_) - radius_ - other.radius < queueGap + 0.05F;
    });
  }

  // Espera a plataforma, embarca e desce do outro lado. Falso quando já não há nada a esperar.
  bool ride() {
    const auto id = own_.get<EntityId>("goFerry");
    // Só quem tem pés embarca: o campo ground é de walker.
    const bool on = walks_ && own_.get<EntityId>("ground") == id;
    const auto known = std::ranges::find(ferries_, id, &Crossing::ferry);
    if (known == ferries_.end() ? !on || !world_.alive(id) : own_.get<bool>("goAboard") && !on) {
      own_.set("goFerry", EntityId{});
      own_.set("goAboard", false);
      own_.set("goWait", 0.0);
      return false;
    }
    if (on) own_.set("goAboard", true);
    // Parou no meio do caminho com ele em cima.
    if (known == ferries_.end()) return hold();
    const EntityFields ferry(world_, id);
    const Vec3 top = ferry.vector("at") + Vec3{0, known->size.y / 2, 0};
    const Vec3 land = own_.vector("goNext");
    const bool ends =
        length(toDeck(land, known->to, known->size, 0)) < length(toDeck(land, known->from, known->size, 0));
    const Vec3 far = ends ? known->to : known->from;
    const Vec3 near = ends ? known->from : known->to;
    if (on) {
      if (length(top - far) < 0.05F) {
        walk(land);
        return true;
      }
      return board(top, known->size);
    }
    // Só embarca se der tempo.
    const Vec3 gap = level(toDeck(at_, top, known->size, radius_));
    const double rested = ferry.number("ferryRested");
    const bool inTime =
        rested < 0.2 || rested + static_cast<double>(length(gap) / std::max(pace_, 0.1F)) < known->rest;
    if (length(top - near) < 0.05F && inTime) return board(top, known->size);
    return hold();
  }
  // Vai para o lugar mais perto em cima dela, longe da beira, e fica.
  bool board(Vec3 top, Vec3 size) {
    const Vec3 way = level(toDeck(at_, top, size, radius_ + 0.1F));
    if (length(way) < 0.05F) return hold();
    walk(at_ + way);
    return true;
  }
  bool hold() {
    own_.set("speed", Vec3{0, own_.vector("speed").y, 0});
    return true;
  }

  void stop() {
    own_.set("goYield", EntityId{});
    const Vec3 speed = own_.vector("speed");
    own_.set("speed", walks_ ? Vec3{0, speed.y, 0} : Vec3{});
    own_.set("goWait", 0.0);
  }

  [[nodiscard]] float gravity() const {
    const EntityFields state(world_, world_.state());
    return std::max(length(state.vector("gravity")) * static_cast<float>(own_.number("fallScale")), 0.01F);
  }

  [[nodiscard]] Errand errandTo(Vec3 goal) const {
    Errand errand{.from = at_,
                  .to = goal,
                  .radius = std::clamp(radius_, 0.05F, 20.0F),
                  .height = height_,
                  .drop = static_cast<float>(own_.number("goDrop")),
                  .pace = pace_,
                  .flat = flat_,
                  .floats = !walks_,
                  .ignores = std::string(own_.text("ignores"))};
    if (walks_) {
      errand.stepUp = static_cast<float>(own_.number("stepUp"));
      errand.slope = static_cast<float>(own_.number("maxSlope"));
      errand.jump = static_cast<float>(own_.number("goJump"));
      errand.gravity = gravity();
      errand.ferries = ferries_;
      errand.aboard = own_.get<EntityId>("ground");
    }
    return errand;
  }

  Result<void> look(Vec3 goal) {
    const auto route = probe_.way(errandTo(goal));
    if (!route) return std::unexpected(route.error());
    // Cada um olha em um passo diferente, para não pesarem todos no mesmo.
    own_.set("goWait", (route->whole ? 1 : 3) * between + (own_.id().slot % 7));
    own_.set("goBlocked", !route->whole);
    // As paradas em que ele já está não contam.
    const auto next = std::ranges::find_if(route->stops, [&](const Stop& stop) {
      const Vec3 away = stop.at - at_;
      return stop.leap > 0 || stop.falls || stop.ferry != EntityId{} ||
             length(walks_ ? level(away) : away) >= reached;
    });
    if (next == route->stops.end()) {
      own_.set("goNext", walks_ ? at_ - Vec3{0, height_ / 2, 0} : at_);
      return {};
    }
    own_.set("goNext", next->at);
    own_.set("goFerry", next->ferry);
    if (next->ferry != EntityId{}) {
      own_.set("goAboard", false);
      ride();
    }
    if (next->leap > 0) take(next->at, next->leap);
    // Quem se deixa cair só passa da beira e, no ar, vai para onde pousa.
    own_.set("goLeap", next->leap > 0 ? 1.0 : 0.0);
    if (next->falls) own_.set("goLeap", 0.0);
    return {};
  }

  // Deixa o chão. O voo dura até ele descer à altura em que vai pousar.
  void take(Vec3 land, float leap) {
    const float g = gravity();
    const float up = land.y - (at_.y - (height_ / 2));
    const float flight = (leap + std::sqrt(std::max((leap * leap) - (2 * g * up), 0.0F))) / g;
    own_.set("goFlight", static_cast<double>(flight));
    own_.set("goLeap", 1.0);
    fly();
    Vec3 speed = own_.vector("speed");
    speed.y = leap;
    own_.set("speed", speed);
  }

  // No ar, a velocidade é a que falta para chegar ao lugar do pouso na hora do pouso.
  void fly() {
    const double left = own_.number("goFlight");
    own_.set("goFlight", std::max(left - static_cast<double>(stepTime), 0.0));
    const Vec3 away = level(own_.vector("goNext") - at_);
    const float wanted = length(away) / std::max(static_cast<float>(left), stepTime);
    const Vec3 across = normalized(away) * std::min(wanted, pace_ * 1.5F);
    own_.set("speed", Vec3{across.x, own_.vector("speed").y, across.z});
  }

  void walk(Vec3 to) {
    const Vec3 left = to - at_;
    const Vec3 way = walks_ ? level(left) : left;
    const float far = length(way);
    // Não passa da parada: chega nela com o que falta.
    float pace = std::min(pace_, far / stepTime);
    Vec3 heading = normalized(way);
    if (const Mover* front = ahead(heading); front != nullptr && (flat_ || isNarrow(heading, *front))) {
      // Não há como passar ao lado: entra na fila, na velocidade de quem está na frente.
      const float gap = length(front->at - at_) - radius_ - front->radius;
      pace = std::clamp(dot(front->speed, heading) + ((gap - queueGap) * 4), 0.0F, pace);
    } else if (!flat_) {
      heading = normalized(heading + aside(heading) * std::min(far, 1.0F));
    }
    Vec3 speed = heading * pace;
    if (walks_) speed.y = own_.vector("speed").y;
    own_.set("speed", speed);
  }

  // O mais perto dos que estão logo à frente e não vêm em sentido contrário.
  [[nodiscard]] const Mover* ahead(Vec3 heading) const {
    const Mover* best = nullptr;
    float bestGap = personalSpace;
    for (const Mover& other : others_) {
      const Vec3 away = other.at - at_;
      const float far = length(away);
      const float gap = far - radius_ - other.radius;
      if (other.id == own_.id() || gap >= bestGap || dot(away, heading) < 0.8F * far) continue;
      if (dot(other.speed, heading) < -0.1F) continue;
      best = &other;
      bestGap = gap;
    }
    return best;
  }
  // Falta lugar dos dois lados para passar por ele?
  [[nodiscard]] bool isNarrow(Vec3 heading, const Mover& front) const {
    const Vec3 right = normalized(cross(heading, {0, 1, 0}));
    const float room = radius_ + front.radius + radius_ + 0.1F;
    const Vec3 beside = at_ + heading * std::max(dot(front.at - at_, heading), 0.0F);
    for (const float side : {1.0F, -1.0F}) {
      if (!solidIn(beside, beside + right * (side * room))) return false;
    }
    return true;
  }

  // Desvia de quem está na frente ou ao lado: cada um para a própria direita, para dois não ficarem se
  // espelhando.
  [[nodiscard]] Vec3 aside(Vec3 heading) const {
    Vec3 push;
    for (const Mover& other : others_) {
      if (other.id == own_.id() || std::abs(other.at.y - at_.y) > height_) continue;
      const Vec3 away = level(at_ - other.at);
      const float gap = length(away) - radius_ - other.radius;
      if (gap > personalSpace || dot(away, heading) > 0.3F * length(away)) continue;
      const EntityFields theirs(world_, other.id);
      if (theirs.get<EntityId>("goYield") != EntityId{} &&
          length(level(theirs.vector("goNook") - other.at)) < 0.2F) {
        continue;  // já deixou o lugar de passar
      }
      const float strength = 1 - (std::max(gap, 0.0F) / personalSpace);
      const Vec3 right = cross(heading, {0, 1, 0});
      push = push + (normalized(away) + right) * (strength * 0.7F);
    }
    return push;
  }

  Probe& probe_;
  World& world_;
  EntityFields own_;
  const std::vector<Mover>& others_;
  const std::vector<Crossing>& ferries_;
  Vec3 at_;
  float radius_, height_ = 0;
  bool walks_, flat_;
  float pace_;
};

}  // namespace

Result<void> stepTravels(World& world, Probe& probe, const std::vector<Crossing>& ferries) {
  std::vector<EntityId> list;
  world.each(World::bit(engineComponent(world, "travel")) | World::bit(engineComponent(world, "body")), list);
  std::vector<Mover> movers;
  for (const EntityId id : list) {
    const EntityFields own(world, id);
    const bool fallen = own.has("actor") && (own.get<bool>("actorLimp") || own.number("actorRise") > 0);
    if (own.get<bool>("going") && !fallen)
      movers.push_back({.id = id,
                        .at = own.vector("at"),
                        .speed = own.vector("speed"),
                        .goal = own.vector("goTo"),
                        .radius = radiusOf(own),
                        .done = own.get<bool>("goDone") && own.get<EntityId>("goAfter") == EntityId{}});
  }
  for (const Mover& mover : movers) {
    if (auto done = Traveller(world, probe, mover, movers, ferries).step(); !done) return done;
  }
  return {};
}

}  // namespace adam
