#include "jogo/game.hpp"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <utility>
#include <vector>

#include "base/error.hpp"
#include "estado/schema.hpp"
#include "estado/visual.hpp"
#include "estado/world.hpp"
#include "fisica/components.hpp"
#include "fisica/physics.hpp"
#include "script/components.hpp"
#include "script/script.hpp"

namespace adam {

namespace {

// Os componentes do jogo e os da engine, juntos.
Result<Schema> readSchema(const GameSource& source) {
  auto components = readComponents("components.luau", source.components);
  if (!components) return std::unexpected(std::move(components).error());
  for (auto list : {placeComponents(), physicsComponents(), visualComponents()}) {
    for (ComponentSpec& engine : list) components->push_back(std::move(engine));
  }
  auto schema = Schema::build(*std::move(components));
  if (!schema) return std::unexpected(Error{std::move(schema).error().message, "components.luau"});
  return schema;
}

}  // namespace

Result<Game> Game::create(const GameSource& source, World world, unsigned threads) {
  Game game;
  game.world_ = std::make_unique<World>(std::move(world));
  auto script = Script::open(*game.world_, "game.luau", source.rules);
  if (!script) return std::unexpected(std::move(script).error());
  game.script_ = *std::move(script);
  game.physics_ = std::make_unique<Physics>(*game.world_, threads);
  return game;
}

Result<Game> Game::start(const GameSource& source, std::uint64_t seed, unsigned threads) {
  auto schema = readSchema(source);
  if (!schema) return std::unexpected(std::move(schema).error());
  World world(*std::move(schema));
  world.random().state = seed;
  for (const char* const name : {"physics", "view", "sky"}) {
    if (const auto component = world.schema().component(name)) world.add(world.state(), *component);
  }
  auto game = create(source, std::move(world), threads);
  if (!game) return game;
  if (auto done = game->script_->start(); !done) return std::unexpected(std::move(done).error());
  if (auto done = game->physics_->sync(); !done) return std::unexpected(std::move(done).error());
  return game;
}

Result<Game> Game::open(const GameSource& source, std::span<const std::byte> photo, unsigned threads) {
  auto schema = readSchema(source);
  if (!schema) return std::unexpected(std::move(schema).error());
  std::vector<std::byte> memory;
  auto world = World::open(*std::move(schema), photo, &memory);
  if (!world) return std::unexpected(std::move(world).error());
  auto game = create(source, *std::move(world), threads);
  if (!game) return game;
  if (auto done = game->physics_->restore(memory); !done) return std::unexpected(std::move(done).error());
  return game;
}

Result<void> Game::step(const Input& input) {
  if (auto done = script_->step(input); !done) return done;
  world_->endStep();
  return physics_->step();
}

}  // namespace adam
