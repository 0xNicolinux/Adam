#include "jogo/game.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "base/error.hpp"
#include "estado/schema.hpp"
#include "estado/visual.hpp"
#include "estado/wave.hpp"
#include "estado/world.hpp"
#include "fisica/components.hpp"
#include "fisica/physics.hpp"
#include "script/components.hpp"
#include "script/script.hpp"
#include "script/tables.hpp"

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
  auto script = Script::open(*game.world_, game.wave_.get(), "game.luau", source.rules);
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

Result<void> Game::checkControls(const KeyTest& known) const {
  for (const auto& [action, keys] : controls_) {
    for (const std::string& key : keys) {
      if (!known(key)) {
        return std::unexpected(
            Error{std::format("{}: não conheço a tecla {}", action, key), "controls.luau"});
      }
    }
  }
  return {};
}

Input Game::input(const KeyTest& held) const {
  Input input;
  for (const auto& [action, keys] : controls_) {
    if (std::ranges::any_of(keys, held)) input[action] = true;
  }
  return input;
}

Result<void> Game::step(const Input& input) {
  if (auto done = script_->step(input); !done) return done;
  world_->endStep();
  return physics_->step();
}

}  // namespace adam
