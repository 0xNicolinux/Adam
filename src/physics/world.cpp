#include "world.hpp"
#include <Jolt/Jolt.h>

#include <Jolt/Core/Factory.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/RegisterTypes.h>
namespace adam::three {
using namespace JPH;
static Vec3 j(V p) { return {p.x, p.y, p.z}; }
struct Setup {
  Setup() {
    RegisterDefaultAllocator();
    Factory::sInstance = new Factory;
    RegisterTypes();
  }
  ~Setup() {
    UnregisterTypes();
    delete Factory::sInstance;
    Factory::sInstance = nullptr;
  }
};
struct Layers final : BroadPhaseLayerInterface,
                      ObjectLayerPairFilter,
                      ObjectVsBroadPhaseLayerFilter {
  uint GetNumBroadPhaseLayers() const override { return 1; }
  BroadPhaseLayer GetBroadPhaseLayer(ObjectLayer) const override {
    return BroadPhaseLayer(0);
  }
  bool ShouldCollide(ObjectLayer, ObjectLayer) const override { return true; }
  bool ShouldCollide(ObjectLayer, BroadPhaseLayer) const override {
    return true;
  }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
  const char *GetBroadPhaseLayerName(BroadPhaseLayer) const override {
    return "solid";
  }
#endif
};
struct World::Impl {
  Layers layers;
  PhysicsSystem system;
  TempAllocatorImpl scratch{2 * 1024 * 1024};
  Ref<CharacterVirtual> player;
  Impl(const std::vector<Box> &solids, V feet) {
    system.Init(512, 0, 512, 256, layers, layers, layers);
    for (auto &b : solids) {
      BodyCreationSettings settings(new BoxShape(j(b.size) * .5f, .01f),
                                    j(b.center), Quat::sIdentity(),
                                    EMotionType::Static, 0);
      system.GetBodyInterface().CreateAndAddBody(settings,
                                                 EActivation::DontActivate);
    }
    system.OptimizeBroadPhase();
    CharacterVirtualSettings cfg;
    cfg.mShape = new CapsuleShape(.55f, .35f);
    cfg.mSupportingVolume = Plane(Vec3::sAxisY(), -.3f);
    player = new CharacterVirtual(&cfg, j(feet) + Vec3(0, .92f, 0),
                                  Quat::sIdentity(), 0, &system);
  }
};
World::World(const std::vector<Box> &solids, V feet) {
  static Setup setup;
  impl = std::make_unique<Impl>(solids, feet);
}
World::~World() = default;
Motion World::move(V v, float dt) {
  auto &c = *impl->player;
  c.SetLinearVelocity(j(v));
  c.Update(dt, Vec3(0, -22, 0), {}, {}, {}, {}, impl->scratch);
  auto p = c.GetPosition();
  return {{p.GetX(), p.GetY() - .92f, p.GetZ()},
          c.IsSupported(),
          int(c.GetActiveContacts().size())};
}
float World::ray(V origin, V dir, float length) const {
  RayCastResult hit;
  return impl->system.GetNarrowPhaseQuery().CastRay(
             RRayCast(j(origin), j(dir) * length), hit)
             ? hit.mFraction * length
             : length;
}
} // namespace adam::three
