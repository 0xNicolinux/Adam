#include "render/scene.hpp"

#include <algorithm>
#include <cstdint>
#include <expected>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/error.hpp"
#include "estado/schema.hpp"
#include "estado/world.hpp"
#include "render/matrix.hpp"

namespace adam {
namespace {

// Lê campos pelo nome. A engine garante que os componentes visuais existem.
class Reader {
 public:
  explicit Reader(const World& world) : world_(world) {}

  [[nodiscard]] std::uint64_t mask(std::string_view component) const {
    const auto index = world_.schema().component(component);
    if (!index) throw std::logic_error("faltam os componentes visuais");
    return world_.schema().withNeeds(*index);
  }
  [[nodiscard]] Vec3 vector(EntityId id, std::string_view name) const {
    return world_.read<Vec3>(id, field(name));
  }
  [[nodiscard]] float number(EntityId id, std::string_view name) const {
    return static_cast<float>(world_.read<double>(id, field(name)));
  }
  [[nodiscard]] bool flag(EntityId id, std::string_view name) const {
    return world_.read<bool>(id, field(name));
  }
  [[nodiscard]] std::string text(EntityId id, std::string_view name) const {
    return std::string(world_.text(world_.read<TextId>(id, field(name))));
  }

 private:
  [[nodiscard]] std::uint32_t field(std::string_view name) const {
    const auto index = world_.schema().field(name);
    if (!index) throw std::logic_error("faltam os componentes visuais");
    return *index;
  }
  const World& world_;
};

// Tudo o que pode haver em qualquer quantidade.
void readObjects(const World& world, const Reader& read, Scene& scene) {
  std::vector<EntityId> found;
  world.each(read.mask("look"), found);
  for (const EntityId id : found) {
    const Vec3 at = read.vector(id, "at");
    const Vec3 scale = read.vector(id, "scale");
    scene.looks.push_back({.id = id,
                           .at = at,
                           .scale = scale,
                           .tint = read.vector(id, "tint"),
                           .rows = placement(at, read.vector(id, "turn"), scale),
                           .glow = read.number(id, "glow"),
                           .model = read.text(id, "model"),
                           .image = read.text(id, "image"),
                           .relief = read.text(id, "relief")});
  }
  world.each(read.mask("lamp"), found);
  for (const EntityId id : found) {
    scene.lamps.push_back({.id = id,
                           .at = read.vector(id, "at"),
                           .light = read.vector(id, "light") * read.number(id, "power"),
                           .reach = read.number(id, "reach")});
  }
  world.each(read.mask("wake"), found);
  for (const EntityId id : found) {
    const Vec3 mark = read.vector(id, "mark");
    scene.wakes.push_back({.id = id,
                           .trail = read.number(id, "trail"),
                           .x = mark.x,
                           .skin = mark.y,
                           .breadth = read.number(id, "breadth"),
                           .strength = read.number(id, "froth"),
                           .time = read.number(id, "wakeTime")});
  }
  std::ranges::stable_sort(scene.wakes, {}, [](const WakePoint& p) { return std::pair(p.trail, p.time); });
}

}  // namespace

Result<Scene> readScene(const World& world) {
  const Reader read(world);
  const EntityId state = world.state();
  Scene scene;
  scene.view = {.eye = read.vector(state, "eye"),
                .toward = read.vector(state, "toward"),
                .lens = read.number(state, "lens"),
                .span = read.number(state, "span"),
                .exposure = read.number(state, "exposure"),
                .antialias = read.flag(state, "antialias")};
  if (scene.view.eye == scene.view.toward) {
    return std::unexpected(Error{"câmera: eye e toward são o mesmo ponto; ela não sabe para onde olhar"});
  }
  if (!(scene.view.lens >= 0 && scene.view.lens <= 170)) {
    return std::unexpected(Error{"câmera: lens vai de 0 a 170 graus"});
  }
  if (scene.view.lens == 0 && !(scene.view.span > 0)) {
    return std::unexpected(Error{"câmera: sem perspectiva, span precisa ser maior que zero"});
  }
  scene.sky = {.sunFrom = normalized(read.vector(state, "sunFrom")),
               .sunLight = read.vector(state, "sunLight"),
               .skyLight = read.vector(state, "skyLight"),
               .groundLight = read.vector(state, "groundLight"),
               .backdrop = read.vector(state, "backdrop"),
               .zenith = read.vector(state, "zenith"),
               .dome = read.flag(state, "dome"),
               .clouds = read.number(state, "clouds")};
  scene.seconds = static_cast<double>(world.frame()) / 60;
  if (length(scene.sky.sunFrom) == 0) return std::unexpected(Error{"céu: sunFrom não pode ser zero"});

  readObjects(world, read, scene);
  std::vector<EntityId> found;
  world.each(read.mask("wave"), found);
  if (found.size() > 1) return std::unexpected(Error{"por enquanto só cabe uma onda por vez"});
  for (const EntityId id : found) {
    scene.sea = {.at = read.vector(id, "at"),
                 .age = read.number(id, "waveAge"),
                 .peel = read.number(id, "peel"),
                 .travel = read.number(id, "travel"),
                 .aging = read.number(id, "aging"),
                 .clarity = read.number(id, "clarity"),
                 .seabed = read.number(id, "seabed"),
                 .deep = read.vector(id, "deepWater"),
                 .shallow = read.vector(id, "shallowWater")};
    if (!(scene.sea->clarity > 0 && scene.sea->seabed > 0)) {
      return std::unexpected(Error{"onda: clarity e seabed precisam ser maiores que zero"});
    }
  }
  return scene;
}

}  // namespace adam
