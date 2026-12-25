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
#include <span>
#include <utility>
#include <vector>

#include "base/error.hpp"
#include "estado/schema.hpp"
#include "estado/world.hpp"
#include "fisica/build.hpp"
#include "fisica/jolt_world.hpp"
#include "fisica/rotation.hpp"
#include "fisica/rows.hpp"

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

  Impl(World& w, unsigned threads) : world(w), rows(w.schema()), jolt(threads) {}

  World& world;
  Rows rows;
  JoltWorld jolt;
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
    if (entry.row.build.kind != BodyKind::fixed)
      jolt.system.GetBodyInterface().ActivateBody(entry.body->GetID());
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
    dropped.push_back(entry->id);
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

  Result<void> putBody(EntityId id, const BodyRow& row) {
    auto& entry = slot(bodies, id);
    JPH::BodyInterface& bodiesOf = jolt.system.GetBodyInterface();
    if (!entry) {
      JPH::BodyCreationSettings settings = bodySettings(row);
      settings.mUserData = std::bit_cast<std::uint64_t>(id);
      settings.mCollisionGroup = JPH::CollisionGroup(jolt.joints, id.slot, 0);
      JPH::Body* body = bodiesOf.CreateBodyWithID(bodyIdOf(id), settings);
      if (body == nullptr) {
        return std::unexpected(
            Error{std::format("física: corpos demais; o máximo é {}", JoltWorld::maxBodies)});
      }
      bodiesOf.AddBody(body->GetID(), row.build.kind == BodyKind::fixed ? JPH::EActivation::DontActivate
                                                                        : JPH::EActivation::Activate);
      // Refeito com o mesmo número: os contatos guardados eram do corpo antigo.
      if (std::ranges::contains(dropped, id)) bodiesOf.InvalidateContactCache(body->GetID());
      entry = std::make_unique<BodyEntry>(id, row, body);
      return {};
    }
    const JPH::BodyID body = entry->body->GetID();
    const BodyPose& old = entry->row.pose;
    const BodyPose& now = row.pose;
    if (now.at != old.at || now.turn != old.turn) {
      wakeAround(*entry->body);
      const JPH::Quat turn = now.turn == old.turn ? entry->body->GetRotation() : quatOf(now.turn);
      bodiesOf.SetPositionAndRotation(body, JPH::RVec3(joltOf(now.at)), turn, JPH::EActivation::Activate);
      wakeAround(*entry->body);
    }
    if (row.build.kind != BodyKind::fixed && (now.speed != old.speed || now.spin != old.spin)) {
      bodiesOf.SetLinearAndAngularVelocity(body, joltOf(now.speed), joltOf(now.spin));
      wake(*entry);
    }
    if (row.friction != entry->row.friction) bodiesOf.SetFriction(body, row.friction);
    if (row.bounce != entry->row.bounce) bodiesOf.SetRestitution(body, row.bounce);
    entry->row = row;
    return {};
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
      if (entry) pairs.push_back(JointFilter::pair(entry->row.build.from.slot, entry->row.build.to.slot));
    }
    jolt.joints->assign(std::move(pairs));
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

  void writeBack() {
    for (auto& entry : bodies) {
      if (!entry || entry->row.build.kind == BodyKind::fixed) continue;
      const JPH::Body& body = *entry->body;
      entry->row.pose = {.at = vecOf(JPH::Vec3(body.GetPosition())),
                         .turn = turnOf(body.GetRotation()),
                         .speed = vecOf(body.GetLinearVelocity()),
                         .spin = vecOf(body.GetAngularVelocity())};
      rows.writePose(world, entry->id, entry->row.pose);
    }
  }
};

Physics::Physics(World& world, unsigned threads) : impl_(std::make_unique<Impl>(world, threads)) {}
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
  return std::move(memory.bytes);
}

Result<void> Physics::restore(std::span<const std::byte> bytes) {
  if (auto done = sync(); !done) return done;
  Memory memory(bytes);
  bool good = impl_->jolt.system.RestoreState(memory);
  for (const auto& entry : impl_->joints) {
    if (entry) entry->joint->RestoreState(memory);
  }
  good = good && !memory.IsFailed() && memory.IsEOF();
  if (!good) return std::unexpected(Error{"a foto está estragada na parte da física"});
  return {};
}

}  // namespace adam
