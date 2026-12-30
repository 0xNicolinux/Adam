#include "jogo/scenes.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "base/error.hpp"
#include "estado/family.hpp"
#include "estado/scene_file.hpp"
#include "estado/schema.hpp"
#include "estado/services.hpp"
#include "estado/space.hpp"
#include "estado/world.hpp"
#include "script/values.hpp"

namespace adam {
namespace {

// Depois de aberta, a cena só fecha um pouco além: quem anda na divisa não a abre e fecha sem parar.
constexpr double slackToClose = 1.1;
// E o que ela pede ao disco começa a ser lido antes.
constexpr double slackToLoad = 1.25;
constexpr double metresToLoad = 15;

std::uint32_t fieldOf(const World& world, std::string_view name) {
  const auto field = world.schema().field(name);
  if (!field) throw std::logic_error("faltam os componentes da engine");
  return *field;
}
template <class T>
T fieldIn(const World& world, EntityId id, std::string_view name) {
  return world.read<T>(id, fieldOf(world, name));
}
std::uint32_t componentOf(const World& world, std::string_view name) {
  const auto component = world.schema().component(name);
  if (!component) throw std::logic_error("faltam os componentes da engine");
  return *component;
}

std::string textIn(const FieldValues& fields, std::string_view name) {
  const auto found = std::ranges::find(fields, name, &FieldValues::value_type::first);
  const auto* const text = found == fields.end() ? nullptr : std::get_if<std::string>(&found->second);
  return text == nullptr ? "" : *text;
}

// As peças de uma cena, criadas a partir do arquivo dela.
class Filling {
 public:
  Filling(World& world, const SceneFile& file, EntityId scene) : world_(world), file_(file), scene_(scene) {}

  Result<std::vector<EntityId>> run(const SceneObject* line) {
    if (auto done = create(); !done) return std::unexpected(done.error());
    for (std::size_t i = 0; i < ids_.size(); ++i) {
      if (auto done = write(ids_[i], file_.objects[i].fields, whereOf(i)); !done)
        return std::unexpected(done.error());
    }
    if (line != nullptr) {
      for (const auto& [called, fields] : line->changes) {
        const auto piece = names_.find(called);
        if (piece == names_.end())
          return std::unexpected(Error{std::format("with.{}: a cena não tem este objeto", called)});
        if (auto done = write(piece->second, fields, "with." + called); !done)
          return std::unexpected(done.error());
      }
    }
    if (auto done = write(world_.state(), file_.state, "state"); !done) return std::unexpected(done.error());
    move();
    return std::move(ids_);
  }

 private:
  [[nodiscard]] std::string whereOf(std::size_t i) const {
    const std::string& called = file_.objects[i].called;
    return called.empty() ? std::format("objeto {}", i + 1) : std::format("objeto {} ({})", i + 1, called);
  }

  Result<void> create() {
    names_["scene"] = scene_;
    const std::uint32_t piece = componentOf(world_, "piece");
    for (std::size_t i = 0; i < file_.objects.size(); ++i) {
      const SceneObject& object = file_.objects[i];
      const auto id = world_.spawn();
      if (!id) return std::unexpected(Error{"objetos demais no mundo"});
      ids_.push_back(*id);
      for (const std::string& name : object.components) {
        const auto component = world_.schema().component(name);
        if (!component)
          return std::unexpected(Error{std::format("{}: não há um componente chamado {}", whereOf(i), name)});
        if (!world_.has(*id, *component)) world_.add(*id, *component);
      }
      world_.add(*id, piece);
      world_.write(*id, fieldOf(world_, "ofScene"), scene_);
      world_.write(*id, fieldOf(world_, "sceneOrder"), static_cast<double>(i + 1));
      if (!world_.set(*id, fieldOf(world_, "called"), object.called)) return tooManyTexts();
      if (object.called.empty()) continue;
      if (!names_.emplace(object.called, *id).second)
        return std::unexpected(Error{std::format("{}: o nome se repete no arquivo", whereOf(i))});
    }
    return {};
  }

  static std::unexpected<Error> tooManyTexts() {
    return std::unexpected(Error{"textos demais no estado, em número ou em tamanho"});
  }

  Result<void> write(EntityId id, const FieldValues& fields, const std::string& where) {
    for (const auto& [name, value] : fields) {
      const auto field = world_.schema().field(name);
      if (!field) return std::unexpected(Error{std::format("{}: não há um campo chamado {}", where, name)});
      const std::uint32_t component = world_.schema().key(*field).component;
      if (!world_.has(id, component)) {
        return std::unexpected(Error{std::format("{}: {} é de {}, que falta nele", where, name,
                                                 world_.schema().components()[component])});
      }
      const FieldType type = world_.schema().key(*field).type;
      const auto* const text = std::get_if<std::string>(&value);
      if (type == FieldType::entity && text != nullptr) {
        const auto other = names_.find(*text);
        if (other == names_.end()) {
          return std::unexpected(Error{
              std::format("{}: {} pede o nome de um objeto deste arquivo; não há {}", where, name, *text)});
        }
        world_.write(id, *field, other->second);
        continue;
      }
      if (static_cast<FieldType>(value.index()) != type) {
        return std::unexpected(Error{std::format("{}: {} é {}", where, name, typeName(type))});
      }
      if (!world_.set(id, *field, value)) return tooManyTexts();
    }
    return {};
  }

  // Os lugares do arquivo são contados a partir da cena.
  void move() {
    const std::uint32_t place = componentOf(world_, "place");
    const std::uint32_t at = fieldOf(world_, "at");
    const std::uint32_t turn = fieldOf(world_, "turn");
    const auto turned = world_.read<Vec3>(scene_, turn);
    const Placed whole{.turn = quatFrom(turned), .at = world_.read<Vec3>(scene_, at)};
    for (const EntityId id : ids_) {
      if (!world_.has(id, place)) continue;
      world_.write(id, at, whole.at + whole.turn * world_.read<Vec3>(id, at));
      const auto own = world_.read<Vec3>(id, turn);
      if (turned != Vec3{})
        world_.write(id, turn, own == Vec3{} ? turned : turnFrom(whole.turn * quatFrom(own)));
    }
  }

  World& world_;
  const SceneFile& file_;
  EntityId scene_;
  std::vector<EntityId> ids_;
  std::map<std::string, EntityId, std::less<>> names_;
};

}  // namespace

Result<Scenes::Known> Scenes::load(const std::string& name) const {
  if (!isFile(name)) {
    return std::unexpected(Error{std::format("“{}” não é uma cena: o nome termina com .scene.luau", name)});
  }
  const auto source = read_(name);
  if (!source) return std::unexpected(source.error());
  auto scene = readSceneFile(name, *source);
  if (!scene) return std::unexpected(std::move(scene).error());
  return std::make_shared<const SceneFile>(*std::move(scene));
}

Result<Scenes::Known> Scenes::file(const std::string& name) {
  return files_.get(name, [&] { return load(name); });
}

Result<EntityId> Scenes::open(const std::string& file, Vec3 at, Vec3 turn) {
  const auto id = world_.spawn();
  if (!id) return std::unexpected(Error{"objetos demais no mundo"});
  world_.add(*id, componentOf(world_, "scene"));
  if (!world_.set(*id, fieldOf(world_, "sceneFile"), file))
    return std::unexpected(Error{"textos demais no estado, em número ou em tamanho"});
  world_.write(*id, fieldOf(world_, "at"), at);
  world_.write(*id, fieldOf(world_, "turn"), turn);
  if (auto done = fill(*id); !done) return std::unexpected(done.error());
  if (auto done = placeChildren(world_); !done) return std::unexpected(done.error());
  return *id;
}

Result<void> Scenes::refuseLoop(EntityId scene, const std::string& name) const {
  const std::uint32_t piece = componentOf(world_, "piece");
  while (world_.has(scene, piece)) {
    scene = fieldIn<EntityId>(world_, scene, "ofScene");
    if (!world_.alive(scene)) break;
    if (world_.text(fieldIn<TextId>(world_, scene, "sceneFile")) == name)
      return std::unexpected(Error{"a cena está dentro dela mesma", name});
  }
  return {};
}

Result<const SceneObject*> Scenes::lineOf(EntityId scene, Known& keep) {
  if (!world_.has(scene, componentOf(world_, "piece"))) return nullptr;
  const auto outer = fieldIn<EntityId>(world_, scene, "ofScene");
  if (!world_.alive(outer)) return nullptr;
  auto whole = file(std::string(world_.text(fieldIn<TextId>(world_, outer, "sceneFile"))));
  if (!whole) return std::unexpected(std::move(whole).error());
  keep = *std::move(whole);
  const auto order = static_cast<std::size_t>(fieldIn<double>(world_, scene, "sceneOrder"));
  return order >= 1 && order <= keep->objects.size() ? &keep->objects[order - 1] : nullptr;
}

Result<void> Scenes::fill(EntityId scene) {
  const std::string name(world_.text(fieldIn<TextId>(world_, scene, "sceneFile")));
  if (auto done = refuseLoop(scene, name); !done) return done;
  const auto known = file(name);
  if (!known) return std::unexpected(known.error());
  Known outer;
  const auto line = lineOf(scene, outer);
  if (!line) return std::unexpected(line.error());
  const auto pieces = Filling(world_, **known, scene).run(*line);
  if (!pieces) return std::unexpected(Error{pieces.error().message, name});
  world_.write(scene, fieldOf(world_, "opened"), true);
  const std::uint32_t inner = componentOf(world_, "scene");
  for (const EntityId id : *pieces) {
    if (!world_.has(id, inner) || !isNear(id)) continue;
    if (auto done = fill(id); !done) return done;
  }
  return {};
}

bool Scenes::isNear(EntityId scene) const {
  const auto within = fieldIn<double>(world_, scene, "openWithin");
  if (within <= 0) return true;
  return distanceTo(scene) < (fieldIn<bool>(world_, scene, "opened") ? within * slackToClose : within);
}

double Scenes::distanceTo(EntityId scene) const {
  return length(fieldIn<Vec3>(world_, scene, "at") - stateField<Vec3>(world_, "eye"));
}

std::vector<std::string> Scenes::coming() const {
  std::vector<std::pair<double, std::string>> found;
  std::vector<EntityId> scenes;
  world_.each(World::bit(componentOf(world_, "scene")), scenes);
  const auto next = stateField<Vec3>(world_, "nextEye");
  for (const EntityId id : scenes) {
    const auto within = fieldIn<double>(world_, id, "openWithin");
    const double away =
        next == Vec3{} ? distanceTo(id)
                       : std::min<double>(distanceTo(id), length(fieldIn<Vec3>(world_, id, "at") - next));
    if (within > 0 && away > (within * slackToLoad) + metresToLoad) continue;
    found.emplace_back(away, world_.text(fieldIn<TextId>(world_, id, "sceneFile")));
  }
  // As de perto antes: são as que aparecem primeiro.
  std::ranges::stable_sort(found, {}, &std::pair<double, std::string>::first);
  std::vector<std::string> out;
  out.reserve(found.size());
  for (auto& [away, name] : found) out.push_back(std::move(name));
  return out;
}

Result<SceneNeeds> Scenes::needsOf(const std::string& name) {
  const auto known = file(name);
  if (!known) return std::unexpected(known.error());
  SceneNeeds out;
  for (const SceneObject& object : (*known)->objects) {
    const auto text = [&](std::string_view field) { return textIn(object.fields, field); };
    // A que tem distância própria é vista quando nascer, em coming().
    const auto within = std::ranges::find(object.fields, "openWithin", &FieldValues::value_type::first);
    const bool waits = within != object.fields.end() && within->second != Value(0.0);
    if (auto scene = text("sceneFile"); !scene.empty() && !waits) out.scenes.push_back(std::move(scene));
    if (auto model = text("model"); !model.empty()) out.models.push_back(std::move(model));
    if (auto solid = text("solid"); !solid.empty()) {
      const std::string shape = text("shape");
      if (shape == "mesh" || shape == "hull")
        out.solids.push_back({.solid = std::move(solid), .hull = shape == "hull"});
    }
    for (const char* const image : {"image", "emitImage", "shaderImage"}) {
      if (auto file = text(image); !file.empty()) out.images.push_back(std::move(file));
    }
    if (auto relief = text("relief"); !relief.empty()) out.reliefs.push_back(std::move(relief));
    if (auto finish = text("finish"); !finish.empty()) out.finishes.push_back(std::move(finish));
    for (const char* const shader : {"shader", "screenShader"}) {
      if (auto file = text(shader); !file.empty()) out.shaders.push_back(std::move(file));
    }
  }
  return out;
}

Result<void> Scenes::step() {
  dropOrphans(world_);
  std::vector<EntityId> scenes;
  world_.each(World::bit(componentOf(world_, "scene")), scenes);
  std::vector<EntityId> pieces;
  world_.each(World::bit(componentOf(world_, "piece")), pieces);
  const auto close = [&](EntityId scene) {
    world_.write(scene, fieldOf(world_, "opened"), false);
    for (const EntityId id : pieces) {
      if (fieldIn<EntityId>(world_, id, "ofScene") == scene) world_.destroy(id);
    }
  };
  for (const EntityId id : scenes) {
    if (!fieldIn<bool>(world_, id, "opened")) continue;
    const std::string name(world_.text(fieldIn<TextId>(world_, id, "sceneFile")));
    if (!isNear(id) || stale_.contains(name)) close(id);
  }
  stale_.clear();
  dropOrphans(world_);
  for (const EntityId id : scenes) {
    if (world_.leaving(id) || fieldIn<bool>(world_, id, "opened") || !isNear(id)) continue;
    if (auto done = fill(id); !done) return done;
  }
  return placeChildren(world_);
}

Result<void> Scenes::renew(const std::string& name) {
  if (!std::ranges::contains(files_.ready(), name)) return {};
  const auto now = load(name);
  if (!now) return std::unexpected(now.error());
  files_.put(name, *now);
  stale_.insert(name);
  return {};
}

}  // namespace adam
