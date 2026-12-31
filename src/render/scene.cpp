#include "render/scene.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <expected>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

#include "base/error.hpp"
#include "estado/model.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"
#include "estado/spark.hpp"
#include "estado/swell.hpp"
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
  // Uma coluna, para quem lê o mesmo campo de muitos objetos: o nome é procurado uma vez só.
  template <class T>
  class Column {
   public:
    Column(const World& world, std::uint32_t field) : world_(world), field_(field) {}
    [[nodiscard]] auto operator()(EntityId id) const {
      if constexpr (std::is_same_v<T, TextId>) {
        return std::string(world_.text(world_.read<TextId>(id, field_)));
      } else if constexpr (std::is_same_v<T, double>) {
        return static_cast<float>(world_.read<double>(id, field_));
      } else {
        return world_.read<T>(id, field_);
      }
    }

   private:
    const World& world_;
    std::uint32_t field_;
  };
  template <class T>
  [[nodiscard]] Column<T> column(std::string_view name) const {
    return {world_, field(name)};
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
  // São milhares: tudo por colunas.
  const auto at = read.column<Vec3>("at");
  const auto turn = read.column<Vec3>("turn");
  const auto scale = read.column<Vec3>("scale");
  const auto tint = read.column<Vec3>("tint");
  const auto glow = read.column<double>("glow");
  const auto opacity = read.column<double>("opacity");
  const auto gloss = read.column<double>("gloss");
  const auto metal = read.column<double>("metal");
  const auto softEdge = read.column<bool>("softEdge");
  const auto coarse = read.column<bool>("coarse");
  const auto shadow = read.column<bool>("shadow");
  const auto stains = read.column<bool>("stains");
  const auto model = read.column<TextId>("model");
  const auto image = read.column<TextId>("image");
  const auto relief = read.column<TextId>("relief");
  const auto finish = read.column<TextId>("finish");
  const auto shader = read.column<TextId>("shader");
  const auto shaderImage = read.column<TextId>("shaderImage");
  const auto dials = read.column<Vec3>("dials");
  const auto dialTint = read.column<Vec3>("dialTint");
  scene.looks.reserve(found.size());
  for (const EntityId id : found) {
    scene.looks.push_back({.id = id,
                           .at = at(id),
                           .scale = scale(id),
                           .tint = tint(id),
                           .rows = placement(at(id), turn(id), scale(id)),
                           .glow = glow(id),
                           .opacity = std::clamp(opacity(id), 0.0F, 1.0F),
                           .gloss = std::min(gloss(id), 1.0F),
                           .metal = std::min(metal(id), 1.0F),
                           .softEdge = softEdge(id),
                           .coarse = coarse(id),
                           .shadow = shadow(id),
                           .stains = stains(id),
                           .model = model(id),
                           .image = image(id),
                           .relief = relief(id),
                           .finish = finish(id),
                           .shader = shader(id),
                           .shaderImage = shaderImage(id),
                           .dials = dials(id),
                           .dialTint = dialTint(id)});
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

void readHulls(const World& world, const Reader& read, Scene& scene) {
  std::vector<EntityId> found;
  world.each(read.mask("hull"), found);
  for (const EntityId id : found) {
    const std::array<Row, 3> rows = placement({}, read.vector(id, "turn"), {1, 1, 1});
    scene.hulls.push_back({.id = id,
                           .at = read.vector(id, "at"),
                           .along = {rows[0][0], rows[1][0], rows[2][0]},
                           .up = {rows[0][1], rows[1][1], rows[2][1]},
                           .length = std::max(read.number(id, "hullLong"), 0.01F),
                           .width = std::max(read.number(id, "hullWide"), 0.01F),
                           .deep = read.number(id, "hullDeep"),
                           .froth = std::clamp(read.number(id, "hullFroth"), 0.0F, 1.0F)});
  }
}

void readMist(const World& world, const Reader& read, Scene& scene) {
  const EntityId state = world.state();
  scene.screen = {.shader = read.text(state, "screenShader"),
                  .dials = read.vector(state, "screenDials"),
                  .tint = read.vector(state, "screenTint")};
  scene.mist = {.sight = std::max(read.number(state, "mistSight"), 0.0F),
                .top = read.number(state, "mistTop"),
                .fade = std::max(read.number(state, "mistFade"), 0.01F),
                .forward = std::clamp(read.number(state, "mistForward"), 0.0F, 0.9F),
                .patches = std::clamp(read.number(state, "mistPatches"), 0.0F, 1.0F),
                .patchSize = std::max(read.number(state, "mistPatchSize"), 0.1F),
                .color = read.vector(state, "mistColor"),
                .wind = read.vector(state, "mistWind")};
  std::vector<EntityId> found;
  world.each(read.mask("fog"), found);
  for (const EntityId id : found) {
    const float sight = read.number(id, "fogSight");
    if (sight <= 0) continue;
    const std::array<Row, 3> rows = placement({}, read.vector(id, "turn"), {1, 1, 1});
    scene.fogs.push_back({.id = id,
                          .at = read.vector(id, "at"),
                          .right = {rows[0][0], rows[1][0], rows[2][0]},
                          .up = {rows[0][1], rows[1][1], rows[2][1]},
                          .forward = {rows[0][2], rows[1][2], rows[2][2]},
                          .size = read.vector(id, "fogSize"),
                          .color = read.vector(id, "fogColor"),
                          .sight = sight,
                          .edge = std::clamp(read.number(id, "fogEdge"), 0.01F, 1.0F)});
  }
}

void readPools(const World& world, const Reader& read, Scene& scene) {
  std::vector<EntityId> found;
  world.each(read.mask("pool"), found);
  for (const EntityId id : found) {
    const std::array<Row, 3> rows = placement({}, read.vector(id, "turn"), {1, 1, 1});
    const Vec3 size = read.vector(id, "poolSize");
    scene.pools.push_back(
        {.id = id,
         .at = read.vector(id, "at"),
         .right = {rows[0][0], rows[1][0], rows[2][0]},
         .up = {rows[0][1], rows[1][1], rows[2][1]},
         .forward = {rows[0][2], rows[1][2], rows[2][2]},
         .half = {std::max(size.x / 2, 0.01F), std::max(size.y, 0.01F), std::max(size.z / 2, 0.01F)},
         .color = read.vector(id, "poolColor"),
         .wind = read.vector(id, "poolWind"),
         .flow = read.vector(id, "poolFlow"),
         .clear = std::max(read.number(id, "poolClear"), 0.01F),
         .waves = std::max(read.number(id, "poolWaves"), 0.0F),
         .waveSize = std::max(read.number(id, "poolWaveSize"), 0.05F),
         .foam = std::max(read.number(id, "poolFoam"), 0.0F)});
  }
  world.each(read.mask("waterRing"), found);
  for (const EntityId id : found) {
    scene.ripples.push_back({.at = read.vector(id, "at"),
                             .from = read.number(id, "ringFrom"),
                             .height = std::clamp(read.number(id, "ringHeight"), 0.0F, 1.0F)});
  }
}

void readDecals(const World& world, const Reader& read, Scene& scene) {
  std::vector<EntityId> found;
  world.each(read.mask("decal"), found);
  for (const EntityId id : found) {
    const std::array<Row, 3> rows = placement({}, read.vector(id, "turn"), {1, 1, 1});
    const Vec3 size = read.vector(id, "decalSize");
    scene.decals.push_back(
        {.id = id,
         .at = read.vector(id, "at"),
         .right = {rows[0][0], rows[1][0], rows[2][0]},
         .up = {rows[0][1], rows[1][1], rows[2][1]},
         .forward = {rows[0][2], rows[1][2], rows[2][2]},
         .half = {std::max(size.x / 2, 0.001F), std::max(size.y / 2, 0.001F), std::max(size.z / 2, 0.001F)},
         .tint = read.vector(id, "decalTint"),
         .show = std::clamp(read.number(id, "decalShow"), 0.0F, 1.0F),
         .gloss = std::min(read.number(id, "decalGloss"), 1.0F),
         .metal = std::min(read.number(id, "decalMetal"), 1.0F),
         .layer = read.number(id, "decalLayer"),
         .image = read.text(id, "decalImage"),
         .relief = read.text(id, "decalRelief")});
  }
}

void addPoses(std::span<const FigurePose> poses, Scene& scene) {
  std::unordered_map<std::uint32_t, const FigurePose*> known;
  for (const FigurePose& pose : poses) known.emplace(pose.id.slot, &pose);
  if (known.empty()) return;
  for (Look& look : scene.looks) {
    const auto pose = known.find(look.id.slot);
    if (pose != known.end() && pose->second->id == look.id) {
      look.bones = pose->second->bones;
      look.part = pose->second->part;
      if (const auto& base = pose->second->base) look.rows = after(look.rows, *base);
    }
  }
}

Emitter readEmitter(const Reader& read, EntityId id) {
  Vec3 launch = read.vector(id, "launch");
  const std::array<Row, 3> turned = placement({}, read.vector(id, "turn"), {1, 1, 1});
  launch = {dot({turned[0][0], turned[0][1], turned[0][2]}, launch),
            dot({turned[1][0], turned[1][1], turned[1][2]}, launch),
            dot({turned[2][0], turned[2][1], turned[2][2]}, launch)};
  return {.id = id,
          .data = {.at = read.vector(id, "at"),
                   .rate = read.number(id, "emitRate"),
                   .launch = launch,
                   .lifetime = read.number(id, "lifetime"),
                   .scatter = read.vector(id, "scatter"),
                   .drag = std::max(read.number(id, "airDrag"), 0.0F),
                   .area = read.vector(id, "birthArea"),
                   .pull = read.number(id, "pull"),
                   .drift = read.vector(id, "drift"),
                   .colorStart = read.vector(id, "colorStart"),
                   .sizeStart = read.number(id, "sizeStart"),
                   .colorEnd = read.vector(id, "colorEnd"),
                   .sizeEnd = read.number(id, "sizeEnd"),
                   .density = std::clamp(read.number(id, "density"), 0.0F, 1.0F),
                   .glow = read.number(id, "emitGlow"),
                   .additive = std::clamp(read.number(id, "additive"), 0.0F, 1.0F),
                   .spin = read.number(id, "whirl"),
                   .stretch = std::max(read.number(id, "stretch"), 0.0F),
                   .veer = read.vector(id, "veer")},
          .from = read.number(id, "emitFrom"),
          .until = read.number(id, "emitUntil"),
          .image = read.text(id, "emitImage")};
}

void readEmitters(const World& world, const Reader& read, std::span<const SparkTrail> trails, Scene& scene) {
  std::vector<EntityId> found;
  world.each(read.mask("emitter"), found);
  for (const EntityId id : found) {
    Emitter& emitter = scene.emitters.emplace_back(readEmitter(read, id));
    const auto trail = std::ranges::find(trails, id, &SparkTrail::id);
    if (trail != trails.end()) emitter.flights = trail->flights;
  }
}

Sky readSky(const Reader& read, EntityId state) {
  const float radius = read.number(state, "worldRadius");
  return {.sunFrom = normalized(read.vector(state, "sunFrom")),
          .sunLight = read.vector(state, "sunLight"),
          .skyLight = read.vector(state, "skyLight"),
          .groundLight = read.vector(state, "groundLight"),
          .backdrop = read.vector(state, "backdrop"),
          .zenith = read.vector(state, "zenith"),
          .disc = std::clamp(read.number(state, "sunDisc"), 0.0F, 1.0F),
          .dome = read.flag(state, "dome"),
          .clouds = read.number(state, "clouds"),
          .haze = std::max(read.number(state, "haze"), 0.0F),
          .photo = read.text(state, "skyPhoto"),
          .photoNext = read.text(state, "skyPhotoNext"),
          .photoTurn = read.number(state, "skyPhotoTurn"),
          .photoNextTurn = read.number(state, "skyPhotoNextTurn"),
          .photoMix = std::clamp(read.number(state, "skyPhotoMix"), 0.0F, 1.0F),
          .photoPower = std::max(read.number(state, "skyPhotoPower"), 0.0F),
          .around = read.text(state, "skyAround"),
          .aroundNext = read.text(state, "skyAroundNext"),
          .aroundPower = std::max(read.number(state, "skyAroundPower"), 0.0F),
          .hazeStart = std::max(read.number(state, "hazeStart"), 0.0F),
          .hazeDrop = std::max(read.number(state, "hazeDrop"), 0.0F),
          .hazeMost = std::clamp(read.number(state, "hazeMost"), 0.0F, 1.0F),
          .hazeGlow = std::max(read.number(state, "hazeGlow"), 0.0F),
          .hazeTint = read.vector(state, "hazeTint"),
          .bend = radius > 0 ? 1 / radius : 0,
          .rays = std::max(read.number(state, "sunRays"), 0.0F)};
}

// As nuvens com volume e o acabamento da imagem.
void readAir(const Reader& read, EntityId state, Scene& scene) {
  scene.clouds = {.base = read.number(state, "cloudBase"),
                  .top = read.number(state, "cloudTop"),
                  .cover = std::clamp(read.number(state, "cloudCover"), 0.0F, 1.0F),
                  .thick = std::max(read.number(state, "cloudThick"), 0.0F),
                  .size = std::max(read.number(state, "cloudSize"), 0.01F),
                  .shadow = std::clamp(read.number(state, "cloudShadow"), 0.0F, 1.0F),
                  .tint = read.vector(state, "cloudTint"),
                  .wind = read.vector(state, "cloudWind")};
  scene.grade = {.bloom = std::clamp(read.number(state, "bloom"), 0.0F, 1.0F),
                 .adaptation = std::clamp(read.number(state, "adaptation"), 0.0F, 1.0F),
                 .contrast = read.number(state, "contrast"),
                 .saturation = read.number(state, "saturation"),
                 .warmth = std::clamp(read.number(state, "warmth"), -1.0F, 1.0F),
                 .vignette = std::clamp(read.number(state, "vignette"), 0.0F, 1.0F),
                 .grain = std::clamp(read.number(state, "grain"), 0.0F, 1.0F),
                 .shadows = read.vector(state, "shadowTint"),
                 .lights = read.vector(state, "lightTint")};
}

}  // namespace

Result<Scene> readScene(const World& world, const Followed& followed) {
  const Reader read(world);
  const EntityId state = world.state();
  Scene scene;
  scene.view = {
      .eye = read.vector(state, "eye"),
      .toward = read.vector(state, "toward"),
      .tilt = read.number(state, "tilt"),
      .lens = read.number(state, "lens"),
      .span = read.number(state, "span"),
      .exposure = read.number(state, "exposure"),
      .antialias = read.flag(state, "antialias"),
      .pixelRows = static_cast<std::uint32_t>(std::clamp(read.number(state, "pixelRows"), 0.0F, 4096.0F))};
  if (scene.view.eye == scene.view.toward) {
    return std::unexpected(Error{"câmera: eye e toward são o mesmo ponto; ela não sabe para onde olhar"});
  }
  if (!(scene.view.lens >= 0 && scene.view.lens <= 170)) {
    return std::unexpected(Error{"câmera: lens vai de 0 a 170 graus"});
  }
  if (scene.view.lens == 0 && !(scene.view.span > 0)) {
    return std::unexpected(Error{"câmera: sem perspectiva, span precisa ser maior que zero"});
  }
  scene.sky = readSky(read, state);
  readAir(read, state, scene);
  scene.shade = {.occlusion = std::clamp(read.number(state, "occlusion"), 0.0F, 1.0F),
                 .occlusionReach = std::max(read.number(state, "occlusionReach"), 0.01F),
                 .contact = std::max(read.number(state, "contactShadow"), 0.0F),
                 .bounce = std::clamp(read.number(state, "rebound"), 0.0F, 1.0F)};
  const float focus = read.number(state, "focusAt");
  scene.lens = {.focus = focus > 0 ? focus : length(scene.view.toward - scene.view.eye),
                .blur = std::clamp(read.number(state, "focusBlur"), 0.0F, 0.1F),
                .motion = std::clamp(read.number(state, "motionBlur"), 0.0F, 1.0F)};
  scene.seconds = static_cast<double>(world.frame()) / 60;
  if (length(scene.sky.sunFrom) == 0) return std::unexpected(Error{"céu: sunFrom não pode ser zero"});

  readObjects(world, read, scene);
  readHulls(world, read, scene);
  readMist(world, read, scene);
  readPools(world, read, scene);
  readDecals(world, read, scene);
  addPoses(followed.poses, scene);
  readEmitters(world, read, followed.trails, scene);
  const auto swells = readSwells(world);
  if (!swells) return std::unexpected(swells.error());
  scene.swells = *swells;
  std::vector<EntityId> found;
  world.each(read.mask("wave"), found);
  for (const EntityId id : found) {
    const Sea sea{.id = id,
                  .at = read.vector(id, "at"),
                  .turn = read.vector(id, "turn").y,
                  .age = read.number(id, "waveAge"),
                  .peel = read.number(id, "peel"),
                  .travel = read.number(id, "travel"),
                  .aging = read.number(id, "aging"),
                  .clarity = read.number(id, "clarity"),
                  .seabed = read.number(id, "seabed"),
                  .size = read.number(id, "waveSize"),
                  .ragged = read.number(id, "peelRagged"),
                  .deep = read.vector(id, "deepWater"),
                  .shallow = read.vector(id, "shallowWater")};
    if (!(sea.clarity > 0 && sea.seabed > 0 && sea.size > 0 && sea.size <= 100)) {
      return std::unexpected(Error{"onda: waveSize, clarity e seabed precisam ser maiores que zero"});
    }
    scene.seas.push_back(sea);
  }
  return scene;
}

}  // namespace adam
