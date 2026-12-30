#include "jogo/game.hpp"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "base/error.hpp"
#include "base/meter.hpp"
#include "estado/family.hpp"
#include "estado/model.hpp"
#include "estado/schema.hpp"
#include "estado/services.hpp"
#include "estado/visual.hpp"
#include "estado/wave.hpp"
#include "estado/world.hpp"
#include "fisica/components.hpp"
#include "fisica/physics.hpp"
#include "jogo/actors.hpp"
#include "jogo/cameras.hpp"
#include "jogo/captions.hpp"
#include "jogo/carvings.hpp"
#include "jogo/ferries.hpp"
#include "jogo/hit_pause.hpp"
#include "jogo/library.hpp"
#include "jogo/limbs.hpp"
#include "jogo/player.hpp"
#include "jogo/scenes.hpp"
#include "jogo/travels.hpp"
#include "script/components.hpp"
#include "script/script.hpp"
#include "script/tables.hpp"

namespace adam {

namespace {

// Os componentes do jogo e os da engine, juntos.
Result<Schema> readSchema(const GameSource& source) {
  auto components = readComponents("components.luau", source.components);
  if (!components) return std::unexpected(std::move(components).error());
  for (auto list : {placeComponents(), familyComponents(), physicsComponents(), visualComponents(),
                    serviceComponents()}) {
    for (ComponentSpec& engine : list) components->push_back(std::move(engine));
  }
  auto schema = Schema::build(*std::move(components));
  if (!schema) return std::unexpected(Error{std::move(schema).error().message, "components.luau"});
  return schema;
}

// O que a engine guarda no objeto state, e o que o jogo pede para guardar.
void fillState(World& world) {
  for (const char* const name : {"physics", "view", "grade", "sky", "mist", "shade", "screenLook", "filming",
                                 "hearing", "options", "system", "kept"}) {
    const auto component = world.schema().component(name);
    if (component && !world.has(world.state(), *component)) world.add(world.state(), *component);
  }
}

}  // namespace

Result<Game> Game::create(const GameSource& source, World world, unsigned threads) {
  Game game;
  game.world_ = std::make_unique<World>(std::move(world));
  if (source.wave) {
    auto shape = readWaveShape("wave.luau", *source.wave);
    if (!shape) return std::unexpected(std::move(shape).error());
    game.wave_ = std::make_unique<const WaveShape>(*std::move(shape));
  }
  if (source.controls) {
    auto controls = readControls("controls.luau", *source.controls);
    if (!controls) return std::unexpected(std::move(controls).error());
    game.controls_ = *std::move(controls);
  }
  game.library_ = source.library ? source.library : std::make_shared<Library>(source.read);
  const FindSolid solids = [from = game.library_.get()](const std::string& name) {
    return from->solid(name);
  };
  game.physics_ = std::make_unique<Physics>(*game.world_, threads, solids, game.wave_.get());
  game.scenes_ = std::make_unique<Scenes>(*game.world_, source.read);
  game.carvings_ = std::make_unique<Carvings>(*game.world_, *game.library_);
  auto script = Script::open({.world = *game.world_,
                              .probe = *game.physics_,
                              .stage = *game.scenes_,
                              .carver = *game.carvings_,
                              .wave = game.wave_.get(),
                              .read = source.read},
                             "game.luau", source.rules);
  if (!script) return std::unexpected(std::move(script).error());
  game.script_ = *std::move(script);
  return game;
}

Result<Game> Game::start(const GameSource& source, std::uint64_t seed, unsigned threads,
                         const PlayerData* player) {
  auto schema = readSchema(source);
  if (!schema) return std::unexpected(std::move(schema).error());
  World world(*std::move(schema));
  world.random().state = seed;
  fillState(world);
  if (player != nullptr) applyPlayer(*player, world);
  auto game = create(source, std::move(world), threads);
  if (!game) return game;
  if (auto done = game->script_->start(); !done) return std::unexpected(std::move(done).error());
  // Antes das cenas, que abrem pela distância até ela, e depois, para olhar o que elas trouxeram.
  if (auto done = stepCameras(*game->world_, *game->physics_); !done)
    return std::unexpected(std::move(done).error());
  if (auto done = game->scenes_->step(); !done) return std::unexpected(std::move(done).error());
  if (auto done = game->carvings_->step(); !done) return std::unexpected(std::move(done).error());
  if (auto done = stepCameras(*game->world_, *game->physics_); !done)
    return std::unexpected(std::move(done).error());
  // Sem isto, a foto do começo guardaria como vivo quem as regras criaram e já destruíram.
  game->world_->removeLeaving();
  if (auto done = stepActors(*game->world_, *game->library_); !done)
    return std::unexpected(std::move(done).error());
  if (auto done = game->physics_->sync(); !done) return std::unexpected(std::move(done).error());
  return game;
}

Result<Game> Game::open(const GameSource& source, std::span<const std::byte> photo, unsigned threads) {
  auto schema = readSchema(source);
  if (!schema) return std::unexpected(std::move(schema).error());
  std::vector<std::byte> memory;
  auto world = World::open(*std::move(schema), photo, &memory);
  if (!world) return std::unexpected(std::move(world).error());
  const bool adapted = world->adapted();
  if (adapted) fillState(*world);
  auto game = create(source, *std::move(world), threads);
  if (!game) return game;
  if (auto done = game->physics_->restore(memory); !done) {
    // Com outros componentes, os corpos podem não ser os mesmos: valem só as colunas.
    const auto fresh = adapted ? game->physics_->sync() : std::move(done);
    if (!fresh) return std::unexpected(fresh.error());
  }
  return game;
}

Result<void> Game::renew(const std::string& file) {
  physics_->renew(file);
  return scenes_->renew(file);
}

Result<void> Game::step(const Input& input) {
  world_->cues().clear();
  if (holdsForHit(*world_, input)) {
    world_->endStep();
    return stepCameras(*world_, *physics_);
  }
  {
    const Meter::Lap lap(meter_, "regras");
    if (auto done = script_->step(afterHit(*world_, input)); !done) return done;
  }
  {
    const Meter::Lap lap(meter_, "cenas");
    if (auto done = scenes_->step(); !done) return done;
    if (auto done = carvings_->step(); !done) return done;
    // Antes da física: o que ela não viu nascer ou mudar não sairia igual de uma foto.
    if (auto done = stepLimbs(*world_, *library_, *physics_); !done) return done;
    stepCaptions(*world_);
    world_->endStep();
  }
  {
    const Meter::Lap lap(meter_, "caminhos");
    const auto ferries = stepFerries(*world_);
    if (!ferries) return std::unexpected(ferries.error());
    if (auto done = stepTravels(*world_, *physics_, *ferries); !done) return done;
    if (auto done = carryChildren(*world_); !done) return done;
  }
  {
    const Meter::Lap lap(meter_, "física");
    if (auto done = physics_->step(); !done) return done;
  }
  const Meter::Lap lap(meter_, "animação e câmera");
  if (auto done = settleChildren(*world_); !done) return done;  // de novo: a física pode ter levado os pais
  if (auto done = stepActors(*world_, *library_); !done) return done;
  return stepCameras(*world_, *physics_);
}

}  // namespace adam
