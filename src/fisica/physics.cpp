#include "fisica/physics.hpp"

#include <Jolt/Jolt.h>  // IWYU pragma: keep
//
#include <Jolt/Core/Reference.h>
#include <Jolt/Geometry/AABox.h>
#include <Jolt/Math/Quat.h>
#include <Jolt/Math/Real.h>
#include <Jolt/Math/Vec3.h>
#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Collision/CollisionGroup.h>
#include <Jolt/Physics/Constraints/TwoBodyConstraint.h>
#include <Jolt/Physics/EActivation.h>
#include <Jolt/Physics/EPhysicsUpdateError.h>
#include <Jolt/Physics/StateRecorder.h>

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <format>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "base/error.hpp"
#include "estado/model.hpp"
#include "estado/probe.hpp"
#include "estado/schema.hpp"
#include "estado/wave.hpp"
#include "estado/world.hpp"
#include "fisica/build.hpp"
#include "fisica/flights.hpp"
#include "fisica/floating.hpp"
#include "fisica/floors.hpp"
#include "fisica/jolt_world.hpp"
#include "fisica/memory_reader.hpp"
#include "fisica/pairs.hpp"
#include "fisica/rotation.hpp"
#include "fisica/rows.hpp"
#include "fisica/search.hpp"
#include "fisica/shapes.hpp"
#include "fisica/walkers.hpp"
#include "fisica/ways.hpp"

namespace adam {
namespace {

// Cada passo é resolvido em dois. Com um só, uma pilha alta de caixas balança cada vez mais.
constexpr int partsPerStep = 2;

class Memory final : public JPH::StateRecorder {
 public:
  Memory() = default;
  explicit Memory(std::span<const std::byte> bytes) : bytes(bytes.begin(), bytes.end()) {}

  void WriteBytes(const void* data, std::size_t size) override {
    const auto* begin = static_cast<const std::byte*>(data);
    bytes.insert(bytes.end(), begin, begin + size);
  }
  void ReadBytes(void* data, std::size_t size) override {
    failed = failed || bytes.size() - at < size;
    if (failed) {
      std::memset(data, 0, size);
      return;
    }
    std::memcpy(data, bytes.data() + at, size);
    at += size;
  }
  [[nodiscard]] bool IsEOF() const override { return at == bytes.size(); }
  [[nodiscard]] bool IsFailed() const override { return failed; }

  std::vector<std::byte> bytes;
  std::size_t at = 0;
  bool failed = false;
};

// As juntas vão à parte: na lista do Jolt, a ordem delas depende da história.
class NoJoints final : public JPH::StateRecorderFilter {
 public:
  [[nodiscard]] bool ShouldSaveConstraint(const JPH::Constraint& /*joint*/) const override { return false; }
};

// O que as colunas pedem neste passo, em ordem de objeto.
template <class Row>
struct Wanted {
  std::vector<EntityId> ids;
  std::vector<Row> rows;

  [[nodiscard]] const Row* find(EntityId id) const {
    const auto found = std::ranges::lower_bound(ids, id.slot, {}, &EntityId::slot);
    if (found == ids.end() || *found != id) return nullptr;
    return &rows[static_cast<std::size_t>(found - ids.begin())];
  }
};

}  // namespace

struct Physics::Impl {
  struct BodyEntry {
    EntityId id;
    BodyRow row;  // como as colunas estavam na última conversa
    JPH::Body* body;
  };
  struct JointEntry {
    EntityId id;
    JointRow row;
    JPH::Ref<JPH::TwoBodyConstraint> joint;
  };

  Impl(World& w, unsigned threads, FindSolid solids, const WaveShape* shape)
      : world(w),
        rows(w.schema()),
        jolt(threads),
        shapes(std::move(solids)),
        walkers(jolt, rows),
        wave(shape) {}

  World& world;
  Columns rows;
  JoltWorld jolt;
  Shapes shapes;
  Walkers walkers;
  Floors floors{jolt};
  Floating floating{jolt, world.schema()};
  const WaveShape* wave;
  bool started = false;  // antes do primeiro passo, uma busca leva as colunas para cá
  // Por lugar do objeto; vazio onde não há corpo ou junta.
  std::vector<std::unique_ptr<BodyEntry>> bodies;
  std::vector<std::unique_ptr<JointEntry>> joints;
  std::vector<EntityId> dropped;  // corpos tirados neste passo

  template <class T>
  static T& slot(std::vector<T>& list, EntityId id) {
    if (list.size() <= id.slot) list.resize(id.slot + std::size_t{1});
    return list[id.slot];
  }

  BodyEntry* bodyOf(EntityId id) {
    if (id.slot >= bodies.size() || !bodies[id.slot] || bodies[id.slot]->id != id) return nullptr;
    return bodies[id.slot].get();
  }

  void dropJoint(std::unique_ptr<JointEntry>& entry) {
    for (const EntityId end : {entry->row.build.from, entry->row.build.to}) {
      if (BodyEntry* body = bodyOf(end)) wake(*body);
    }
    jolt.system.RemoveConstraint(entry->joint);
    entry.reset();
  }

  void wake(const BodyEntry& entry) {
    if (!entry.body->IsStatic()) jolt.system.GetBodyInterface().ActivateBody(entry.body->GetID());
  }

  // Quem dormia encostado neste corpo precisa acordar e notar a mudança.
  void wakeAround(const JPH::Body& body) {
    JPH::AABox box = body.GetWorldSpaceBounds();
    box.ExpandBy(JPH::Vec3::sReplicate(0.1F));
    jolt.system.GetBodyInterface().ActivateBodiesInAABox(box, {}, {});
  }

  void dropBody(std::unique_ptr<BodyEntry>& entry) {
    JPH::BodyInterface& bodiesOf = jolt.system.GetBodyInterface();
    const JPH::BodyID id = entry->body->GetID();
    wakeAround(*entry->body);
    if (entry->body->IsStatic()) floors.forget(entry->body->GetWorldSpaceBounds());
    dropped.push_back(entry->id);
    walkers.drop(entry->id.slot);
    bodiesOf.RemoveBody(id);
    bodiesOf.DestroyBody(id);
    entry.reset();
  }

  // Tira o que sumiu ou mudou de definição. As juntas saem antes dos corpos que elas prendem.
  void dropStale(const Wanted<BodyRow>& wantedBodies, const Wanted<JointRow>& wantedJoints) {
    const auto stale = [](const auto& entry, const auto& wanted) {
      const auto* row = wanted.find(entry.id);
      return row == nullptr || !(row->build == entry.row.build);
    };
    const auto staleEnd = [&](EntityId id) {
      const BodyEntry* entry = bodyOf(id);
      return entry == nullptr || stale(*entry, wantedBodies);
    };
    for (auto& entry : joints) {
      if (entry &&
          (stale(*entry, wantedJoints) || staleEnd(entry->row.build.from) || staleEnd(entry->row.build.to))) {
        dropJoint(entry);
      }
    }
    for (auto& entry : bodies) {
      if (entry && stale(*entry, wantedBodies)) dropBody(entry);
    }
  }

  Result<void> makeBody(EntityId id, const BodyRow& row, std::unique_ptr<BodyEntry>& entry) {
    const auto groups = jolt.rules->bitsOf(world.text({row.build.group}));
    const auto ignores = jolt.rules->bitsOf(world.text({row.build.ignores}));
    if (!groups || !ignores) return std::unexpected(Error{"física: grupos demais; o máximo é 64 nomes"});
    const auto shape = shapes.make(row.build, std::string(world.text({row.build.solid})));
    if (!shape) return std::unexpected(shape.error());
    jolt.rules->put(
        id.slot,
        {.groups = *groups, .ignores = *ignores, .clan = row.build.clan, .oneWay = row.build.oneWay});
    JPH::BodyCreationSettings settings = bodySettings(row, *shape);
    settings.mUserData = std::bit_cast<std::uint64_t>(id);
    settings.mCollisionGroup = JPH::CollisionGroup(jolt.rules, id.slot, 0);
    JPH::BodyInterface& bodiesOf = jolt.system.GetBodyInterface();
    JPH::Body* body = bodiesOf.CreateBodyWithID(bodyIdOf(id), settings);
    if (body == nullptr) {
      return std::unexpected(
          Error{std::format("física: corpos demais; o máximo é {}", JoltWorld::maxBodies)});
    }
    bodiesOf.AddBody(body->GetID(),
                     body->IsStatic() ? JPH::EActivation::DontActivate : JPH::EActivation::Activate);
    if (body->IsStatic()) floors.forget(body->GetWorldSpaceBounds());
    // Refeito com o mesmo número: os contatos guardados eram do corpo antigo.
    if (std::ranges::contains(dropped, id)) bodiesOf.InvalidateContactCache(body->GetID());
    entry = std::make_unique<BodyEntry>(id, row, body);
    return {};
  }

  Result<void> putBody(EntityId id, const BodyRow& row) {
    auto& entry = slot(bodies, id);
    const bool fresh = !entry;
    if (fresh) {
      if (auto done = makeBody(id, row, entry); !done) return done;
    } else {
      moveBody(*entry, row);
      entry->row = row;
    }
    if (!row.build.walks) return {};
    const auto how = rows.walker(world, id);
    if (!how) return std::unexpected(how.error());
    walkers.put(id, row, *how, *entry->body, fresh);
    return {};
  }

  // Leva para um corpo que já existe o que as regras mudaram.
  void moveBody(const BodyEntry& entry, const BodyRow& row) {
    JPH::BodyInterface& bodiesOf = jolt.system.GetBodyInterface();
    const JPH::BodyID body = entry.body->GetID();
    const BodyPose& old = entry.row.pose;
    const BodyPose& now = row.pose;
    if (now.at != old.at || now.turn != old.turn) {
      wakeAround(*entry.body);
      if (entry.body->IsStatic()) floors.forget(entry.body->GetWorldSpaceBounds());
      const JPH::Quat turn = now.turn == old.turn ? entry.body->GetRotation() : quatOf(now.turn);
      bodiesOf.SetPositionAndRotation(body, JPH::RVec3(joltOf(now.at)), turn, JPH::EActivation::Activate);
      wakeAround(*entry.body);
      if (entry.body->IsStatic()) floors.forget(entry.body->GetWorldSpaceBounds());
    }
    // A velocidade de quem tem walker é a do passo dele.
    if (!row.build.walks && !entry.body->IsStatic() && (now.speed != old.speed || now.spin != old.spin)) {
      bodiesOf.SetLinearAndAngularVelocity(body, joltOf(now.speed), joltOf(now.spin));
      wake(entry);
    }
    if (row.friction != entry.row.friction) bodiesOf.SetFriction(body, row.friction);
    if (row.bounce != entry.row.bounce) bodiesOf.SetRestitution(body, row.bounce);
  }

  void putJoint(EntityId id, const JointRow& row) {
    BodyEntry* from = bodyOf(row.build.from);
    BodyEntry* to = bodyOf(row.build.to);
    if (from == nullptr || to == nullptr || from == to) return;  // solta até ter os dois corpos
    auto& entry = slot(joints, id);
    const bool fresh = !entry;
    if (fresh) {
      entry = std::make_unique<JointEntry>(id, row, makeJoint(row.build, id.slot, *from->body, *to->body));
      jolt.system.AddConstraint(entry->joint);
    }
    if (!fresh && row.bend == entry->row.bend && row.strength == entry->row.strength &&
        row.stiffness == entry->row.stiffness) {
      return;
    }
    driveJoint(*entry->joint, row);
    entry->row = row;
    wake(*from);
    wake(*to);
  }

  void updateFilter() {
    std::vector<std::uint64_t> pairs;
    for (const auto& entry : joints) {
      if (entry) pairs.push_back(PairRules::pair(entry->row.build.from.slot, entry->row.build.to.slot));
    }
    jolt.rules->assignJoints(std::move(pairs));
  }

  Result<void> sync() {
    Wanted<BodyRow> wantedBodies;
    Wanted<JointRow> wantedJoints;
    world.each(rows.bodyMask(), wantedBodies.ids);
    world.each(rows.jointMask(), wantedJoints.ids);
    for (const EntityId id : wantedBodies.ids) {
      const auto row = rows.body(world, id);
      if (!row) return std::unexpected(row.error());
      wantedBodies.rows.push_back(*row);
    }
    for (const EntityId id : wantedJoints.ids) {
      const auto row = rows.joint(world, id);
      if (!row) return std::unexpected(row.error());
      wantedJoints.rows.push_back(*row);
    }
    dropped.clear();
    dropStale(wantedBodies, wantedJoints);
    for (std::size_t i = 0; i < wantedBodies.ids.size(); ++i) {
      if (auto done = putBody(wantedBodies.ids[i], wantedBodies.rows[i]); !done) return done;
    }
    for (std::size_t i = 0; i < wantedJoints.ids.size(); ++i)
      putJoint(wantedJoints.ids[i], wantedJoints.rows[i]);
    updateFilter();
    return {};
  }

  // Na abertura da partida, os objetos recém-criados já contam nas buscas.
  Result<void> settle() { return started ? Result<void>{} : sync(); }

  void writeBack() {
    for (auto& entry : bodies) {
      if (!entry || entry->body->IsStatic()) continue;
      if (entry->row.build.walks) {
        walkers.writeBack(world, entry->id, entry->row.pose);
        rows.writePose(world, entry->id, entry->row.pose);
        continue;
      }
      entry->row.pose = poseOf(*entry->body);
      rows.writePose(world, entry->id, entry->row.pose);
    }
  }

  static BodyPose poseOf(const JPH::Body& body) {
    return {.at = vecOf(JPH::Vec3(body.GetPosition())),
            .turn = turnOf(body.GetRotation()),
            .speed = vecOf(body.GetLinearVelocity()),
            .spin = vecOf(body.GetAngularVelocity())};
  }

  // De volta de uma foto: o que a engine mudou depois da física, como o lugar exato de um filho, ainda é
  // novidade para ela, como era na partida inteira.
  void recall() {
    for (auto& entry : bodies) {
      if (entry && !entry->body->IsStatic() && !entry->row.build.walks)
        entry->row.pose = poseOf(*entry->body);
    }
  }
};

Physics::Physics(World& world, unsigned threads, FindSolid solids, const WaveShape* wave)
    : impl_(std::make_unique<Impl>(world, threads, std::move(solids), wave)) {}
Physics::~Physics() = default;

Result<void> Physics::sync() { return impl_->sync(); }

Result<void> Physics::step() {
  if (auto done = sync(); !done) return done;
  const auto gravity = impl_->rows.gravity(impl_->world);
  if (!gravity) return std::unexpected(gravity.error());
  JoltWorld& jolt = impl_->jolt;
  if (jolt.system.GetGravity() != joltOf(*gravity)) {
    jolt.system.SetGravity(joltOf(*gravity));
    for (const auto& entry : impl_->bodies) {
      if (entry) impl_->wake(*entry);
    }
  }
  impl_->started = true;
  impl_->walkers.step(impl_->world, *gravity);
  if (auto done = impl_->floating.step(impl_->world, impl_->wave, *gravity); !done) return done;
  const JPH::EPhysicsUpdateError error =
      jolt.system.Update(1.0F / 60, partsPerStep, &jolt.scratch, jolt.jobs.get());
  if (error != JPH::EPhysicsUpdateError::None) {
    return std::unexpected(Error{"física: contatos demais ao mesmo tempo. Use menos corpos encostados"});
  }
  impl_->writeBack();
  jolt.hits.take(impl_->world.hits());
  return {};
}

std::vector<std::byte> Physics::memory() const {
  Memory memory;
  const NoJoints filter;
  impl_->jolt.system.SaveState(memory, JPH::EStateRecorderState::All, &filter);
  for (const auto& entry : impl_->joints) {
    if (entry) entry->joint->SaveState(memory);
  }
  impl_->walkers.save(memory);
  return std::move(memory.bytes);
}

Result<void> Physics::restore(std::span<const std::byte> bytes) {
  if (auto done = sync(); !done) return done;
  std::vector<std::size_t> joints;
  for (const auto& entry : impl_->joints) {
    if (!entry) continue;
    Memory own;
    entry->joint->SaveState(own);
    joints.push_back(own.bytes.size());
  }
  if (!isSoundMemory(bytes,
                     {.system = impl_->jolt.system, .joints = joints, .walkers = impl_->walkers.count()})) {
    return std::unexpected(Error{"a foto está estragada na parte da física"});
  }
  Memory memory(bytes);
  bool good = impl_->jolt.system.RestoreState(memory);
  for (const auto& entry : impl_->joints) {
    if (entry) entry->joint->RestoreState(memory);
  }
  impl_->walkers.restore(memory);
  impl_->recall();
  impl_->started = true;
  good = good && !memory.IsFailed() && memory.IsEOF();
  if (!good) return std::unexpected(Error{"a foto está estragada na parte da física"});
  return {};
}

void Physics::prepare(const std::string& solid, bool hull) {
  impl_->shapes.prepare(hull ? BodyShape::hull : BodyShape::mesh, solid);
}

void Physics::renew(const std::string& file) {
  impl_->shapes.forget(file);
  for (auto& entry : impl_->bodies) {
    // Zero não é o número de nenhum arquivo: o passo seguinte vê que o corpo mudou e o refaz.
    if (entry && isFrom(impl_->world.text({entry->row.build.solid}), file)) entry->row.build.solid = 0;
  }
}

Result<std::optional<Finding>> Physics::first(const Path& path) {
  if (auto done = impl_->settle(); !done) return std::unexpected(done.error());
  const auto found = searchAlong(impl_->jolt, path, true);
  if (!found) return std::unexpected(found.error());
  return found->empty() ? std::nullopt : std::optional(found->front());
}

Result<std::vector<Finding>> Physics::along(const Path& path) {
  if (auto done = impl_->settle(); !done) return std::unexpected(done.error());
  return searchAlong(impl_->jolt, path, false);
}

Result<std::vector<EntityId>> Physics::inside(const Zone& zone) {
  if (auto done = impl_->settle(); !done) return std::unexpected(done.error());
  return searchInside(impl_->jolt, zone);
}

Result<Route> Physics::way(const Errand& errand) {
  if (auto done = impl_->settle(); !done) return std::unexpected(done.error());
  const auto ignores = impl_->jolt.rules->bitsOf(errand.ignores);
  if (!ignores) return std::unexpected(Error{"física: grupos demais; o máximo é 64 nomes"});
  if (errand.floats && !errand.flat) return findFlight(impl_->floors, errand, *ignores);
  return findRoute(impl_->floors, errand, *ignores);
}

}  // namespace adam
