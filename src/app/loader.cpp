#include "app/loader.hpp"

#include <algorithm>
#include <cstddef>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "app/folder.hpp"
#include "app/mentions.hpp"
#include "app/picture.hpp"
#include "jogo/game.hpp"
#include "jogo/scenes.hpp"
#include "render/preparer.hpp"
#include "render/shrink.hpp"
#include "som/sound.hpp"

namespace adam {

namespace {

// Um jogo pode citar todas as fases dele nas regras: só as primeiras são adiantadas.
constexpr std::size_t mostScenes = 8;

}  // namespace

Loader::Loader(Game& game, Picture* picture, Sound* sound, Folder& folder)
    : game_(game),
      picture_(picture),
      sound_(sound),
      folder_(folder),
      workers_(std::clamp(std::thread::hardware_concurrency() / 2, 1U, 4U)) {
  workers_.add([this] { loadRules(); });
  follow();
}

void Loader::follow() {
  const std::vector<std::string> coming = game_.comingScenes();
  const std::set<std::string> now(coming.begin(), coming.end());
  if (!std::ranges::includes(near_, now)) {
    // Algo novo por perto. Uma cena que já esteve aqui pode ter saído da placa: olha todas de novo.
    const std::scoped_lock lock(mutex_);
    asked_.clear();
  }
  near_ = now;
  for (const std::string& name : coming) askScene(name);
}

void Loader::rest() {
  workers_.rest();
  near_.clear();
  asked_.clear();
}

void Loader::askScene(const std::string& name) {
  {
    const std::scoped_lock lock(mutex_);
    if (!asked_.insert(name).second) return;
  }
  workers_.add([this, name] { loadScene(name); });
}

void Loader::loadScene(const std::string& name) {
  // Um erro aqui não para nada: ele volta, com o lugar certo, quando a cena abrir.
  const auto needs = game_.needsOf(name);
  if (!needs) return;
  load(*needs);
}

void Loader::loadRules() {
  const auto rules = folder_.read("game.luau");
  if (!rules) return;
  Mentions found = mentionsOf(
      *rules, [this](const std::string& name) { return folder_.read(name); },
      [this](const std::string& pattern) { return folder_.matching(pattern); });
  found.needs.scenes.resize(std::min(found.needs.scenes.size(), mostScenes));
  load(found.needs, false);
  if (picture_ != nullptr) {
    for (const std::string& name : found.screens)
      workers_.add([this, name] { picture_->screens().prepare(name); }, false);
  }
  if (sound_ != nullptr) sound_->prepare(found.sounds);
}

void Loader::load(const SceneNeeds& needs, bool soon) {
  for (const std::string& scene : needs.scenes) askScene(scene);
  for (const auto& body : needs.solids) workers_.add([this, body] { game_.prepare(body); }, soon);
  if (picture_ == nullptr) return;
  Preparer& images = picture_->preparer();
  for (const std::string& model : needs.models)
    workers_.add([&images, model] { images.prepareModel(model); }, soon);
  for (const std::string& image : needs.images)
    workers_.add([&images, image] { images.prepareTexture({image, Meaning::color}); }, soon);
  for (const std::string& relief : needs.reliefs)
    workers_.add([&images, relief] { images.prepareTexture({relief, Meaning::relief}); }, soon);
  for (const std::string& finish : needs.finishes)
    workers_.add([&images, finish] { images.prepareTexture({finish, Meaning::finish}); }, soon);
  for (const std::string& around : needs.arounds)
    workers_.add([&images, around] { images.prepareTexture({around, Meaning::around}); }, soon);
  // Sempre na frente: são poucos, e são os que mais demoram.
  for (const std::string& shader : needs.shaders)
    workers_.add([this, shader] { picture_->prepareShader(shader); }, true);
}

}  // namespace adam
