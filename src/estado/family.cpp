#include "estado/family.hpp"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "base/error.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"
#include "estado/world.hpp"

namespace adam {

std::vector<ComponentSpec> familyComponents() {
  using Text = std::string;
  return {
      // Preso a outro objeto: a cada passo, at e turn saem dos do pai. Se o pai for destruído, ele vai junto.
      {"child",
       {{"parent", EntityId{}},  // vazio: solto, fica onde está
        {"localAt", Vec3{}},     // onde ele fica, visto do pai
        {"localTurn", Vec3{}},   // e o giro dele em relação ao do pai
        // Já esteve no lugar: daí em diante, um corpo moved vai até ele andando. Quem escreve é a engine.
        {"childPlaced", false}},
       "place"},
      // Um arquivo de cena no mundo, em at e com turn: a fase, um pedaço dela ou um objeto pronto. As peças
      // são criadas no fim do passo em que ele nasce; scenes.open as cria na hora.
      {"scene",
       {{"sceneFile", Text("")},  // arquivo .scene.luau da pasta do jogo
        // Só existe com a câmera a menos desta distância, em metros; um pouco além, ela fecha e as peças
        // somem. O que precisa durar fica fora dela. 0 = sempre aberta.
        {"openWithin", 0.0},
        {"opened", false}},  // quem escreve é a engine
       "place"},
      // Um mapa de blocos ou um terreno que as regras podem mudar, com carve.set e carve.dig. Já traz a
      // aparência, o corpo e as lajes; o canto dele fica em at.
      {"carve",
       {{"carveFile", Text("")},   // .map.luau ou .terrain.luau
        {"carveGroup", Text("")},  // o group dos corpos dele
        {"carveFriction", 0.5},
        {"carveOpen", false}},  // quem escreve é a engine
       "place"},
      // Um pedaço de um carve. A engine cria, muda e apaga.
      {"chunk",
       {{"chunkOf", EntityId{}},
        {"chunkName", Text("")},  // o arquivo, o lugar e tudo o que já mudou nele
        {"chunkFrom", Vec3{}},
        {"chunkLedges", false}},
       "place"},
      // Todo objeto que veio de uma cena tem este.
      {"piece",
       {{"ofScene", EntityId{}},
        {"called", Text("")},    // o nome dele no arquivo
        {"sceneOrder", 0.0}}}};  // que linha da lista do arquivo o criou, contando de 1
}

namespace {

std::uint32_t known(std::optional<std::uint32_t> index) {
  if (!index) throw std::logic_error("faltam os componentes da engine");
  return *index;
}

constexpr float stepTime = 1.0F / 60;
constexpr float farthest = 2;  // um corpo que muda mais que isto em um passo pula, em vez de andar

enum class Moment { rules, body, end };  // depois das regras, logo antes da física e no fim do passo

// Põe os filhos no lugar, sempre o pai antes do filho. Os corpos moved vão com velocidade, para levar quem
// está em cima e empurrar quem está na frente.
class Placing {
 public:
  Placing(World& world, Moment moment)
      : world_(world),
        moment_(moment),
        child_(known(world.schema().component("child"))),
        place_(known(world.schema().component("place"))),
        parent_(known(world.schema().field("parent"))),
        localAt_(known(world.schema().field("localAt"))),
        localTurn_(known(world.schema().field("localTurn"))),
        at_(known(world.schema().field("at"))),
        turn_(known(world.schema().field("turn"))),
        placed_(known(world.schema().field("childPlaced"))),
        body_(known(world.schema().component("body"))),
        walker_(known(world.schema().component("walker"))),
        kind_(known(world.schema().field("kind"))),
        speed_(known(world.schema().field("speed"))),
        spin_(known(world.schema().field("spin"))) {}

  Result<void> all() {
    std::vector<EntityId> found;
    world_.each(world_.schema().withNeeds(child_), found);
    for (const EntityId id : found) {
      if (auto done = climb(id); !done) return done;
    }
    return {};
  }

 private:
  // Sobe até um pai que já está no lugar e desce pondo cada um.
  Result<void> climb(EntityId id) {
    std::vector<EntityId> line;
    while (world_.has(id, child_) && !done_[id.slot]) {
      const auto parent = world_.read<EntityId>(id, parent_);
      line.push_back(id);
      if (!world_.alive(parent)) break;
      if (line.size() > maxDepth) {
        return std::unexpected(Error{std::format("child: os objetos {}.{} e {}.{} estão presos um ao outro",
                                                 id.slot, id.generation, parent.slot, parent.generation)});
      }
      id = parent;
    }
    for (; !line.empty(); line.pop_back()) {
      if (moment_ == Moment::body) {
        carry(line.back());
      } else {
        put(line.back());
      }
      done_[line.back().slot] = true;
    }
    return {};
  }

  struct Pose {
    Vec3 at, turn;
  };
  [[nodiscard]] Pose poseOf(EntityId id) const {
    return {.at = world_.read<Vec3>(id, at_), .turn = world_.read<Vec3>(id, turn_)};
  }
  [[nodiscard]] Pose under(const Pose& parent, EntityId id) const {
    const auto localTurn = world_.read<Vec3>(id, localTurn_);
    const Placed whole = Placed{.turn = quatFrom(parent.turn), .at = parent.at} *
                         Placed{.turn = quatFrom(localTurn), .at = world_.read<Vec3>(id, localAt_)};
    // Sem giro próprio, o do pai passa sem arredondar.
    return {.at = whole.at, .turn = localTurn == Vec3{} ? parent.turn : turnFrom(whole.turn)};
  }
  void write(EntityId id, const Pose& pose) {
    world_.write(id, at_, pose.at);
    world_.write(id, turn_, pose.turn);
  }
  [[nodiscard]] bool hasParent(EntityId id) const {
    const auto parent = world_.read<EntityId>(id, parent_);
    return world_.alive(parent) && world_.has(parent, place_);
  }
  // Um corpo que já está no lugar e vai de um passo a outro andando.
  [[nodiscard]] bool rides(EntityId id) const {
    return world_.read<bool>(id, placed_) && world_.has(id, body_) && !world_.has(id, walker_) &&
           world_.text(world_.read<TextId>(id, kind_)) == "moved";
  }

  void put(EntityId id) {
    if (!hasParent(id) || (moment_ == Moment::rules && rides(id))) return;
    write(id, under(poseOf(world_.read<EntityId>(id, parent_)), id));
    if (moment_ == Moment::end) world_.write(id, placed_, true);
  }

  // Onde a física vai deixar quem não é filho de ninguém.
  [[nodiscard]] Pose ahead(EntityId id) const {
    Pose pose = poseOf(id);
    if (!world_.has(id, body_) || world_.text(world_.read<TextId>(id, kind_)) == "fixed") return pose;
    pose.at = pose.at + world_.read<Vec3>(id, speed_) * stepTime;
    const auto spin = world_.read<Vec3>(id, spin_);
    if (spin != Vec3{}) pose.turn = turnFrom(quatFrom(spin * stepTime) * quatFrom(pose.turn));
    return pose;
  }
  // Dá a um corpo a velocidade que o leva, neste passo, ao lugar em que o pai vai estar.
  void carry(EntityId id) {
    if (!hasParent(id)) {
      if (rides(id)) {
        world_.write(id, speed_, Vec3{});
        world_.write(id, spin_, Vec3{});
      }
      if (world_.read<bool>(id, placed_)) world_.write(id, placed_, false);
      return;
    }
    const auto parent = world_.read<EntityId>(id, parent_);
    const auto known = goals_.find(parent.slot);
    const Pose goal = under(known != goals_.end() ? known->second : ahead(parent), id);
    goals_[id.slot] = goal;
    if (!rides(id)) return;
    const Pose now = poseOf(id);
    const Vec3 way = goal.at - now.at;
    if (length(way) > farthest) {
      write(id, goal);
      world_.write(id, speed_, Vec3{});
      world_.write(id, spin_, Vec3{});
      return;
    }
    world_.write(id, speed_, way * (1 / stepTime));
    world_.write(id, spin_,
                 goal.turn == now.turn
                     ? Vec3{}
                     : turnFrom(quatFrom(goal.turn) * inverse(quatFrom(now.turn))) * (1 / stepTime));
  }

  static constexpr std::size_t maxDepth = 256;
  World& world_;
  Moment moment_;
  std::uint32_t child_, place_, parent_, localAt_, localTurn_, at_, turn_;
  std::uint32_t placed_, body_, walker_, kind_, speed_, spin_;
  std::unordered_map<std::uint32_t, bool> done_;
  std::unordered_map<std::uint32_t, Pose> goals_;
};

}  // namespace

Result<void> placeChildren(World& world) { return Placing(world, Moment::rules).all(); }
Result<void> carryChildren(World& world) { return Placing(world, Moment::body).all(); }
Result<void> settleChildren(World& world) { return Placing(world, Moment::end).all(); }

void dropOrphans(World& world) {
  const Schema& schema = world.schema();
  const std::uint32_t child = known(schema.component("child"));
  const std::uint32_t piece = known(schema.component("piece"));
  const std::uint32_t parent = known(schema.field("parent"));
  const std::uint32_t scene = known(schema.field("ofScene"));
  const auto lost = [&](EntityId owner) {
    return owner != EntityId{} && (!world.alive(owner) || world.leaving(owner));
  };
  std::vector<EntityId> children;
  std::vector<EntityId> pieces;
  // Quem sai pode levar outros: repete até ninguém mais sair.
  for (bool again = true; again;) {
    again = false;
    world.each(World::bit(child), children);
    world.each(World::bit(piece), pieces);
    for (const EntityId id : children) {
      if (!lost(world.read<EntityId>(id, parent))) continue;
      world.destroy(id);
      again = true;
    }
    for (const EntityId id : pieces) {
      if (world.leaving(id) || !lost(world.read<EntityId>(id, scene))) continue;
      world.destroy(id);
      again = true;
    }
  }
}

std::optional<EntityId> findPiece(const World& world, std::string_view called,
                                  std::optional<EntityId> scene) {
  const Schema& schema = world.schema();
  const std::uint32_t name = known(schema.field("called"));
  const std::uint32_t owner = known(schema.field("ofScene"));
  std::vector<EntityId> pieces;
  world.each(World::bit(known(schema.component("piece"))), pieces);
  for (const EntityId id : pieces) {
    if (world.text(world.read<TextId>(id, name)) != called) continue;
    if (!scene || world.read<EntityId>(id, owner) == *scene) return id;
  }
  return std::nullopt;
}

}  // namespace adam
