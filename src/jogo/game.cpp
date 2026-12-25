#include "jogo/game.hpp"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <utility>

#include "base/error.hpp"
#include "estado/world.hpp"
#include "script/components.hpp"
#include "script/script.hpp"

namespace adam {

Result<Game> Game::create(const GameSource& source, World world) {
  Game game;
  game.world_ = std::make_unique<World>(std::move(world));
  auto script = Script::open(*game.world_, "game.luau", source.rules);
  if (!script) return std::unexpected(std::move(script).error());
  game.script_ = *std::move(script);
  return game;
}

Result<Game> Game::start(const GameSource& source, std::uint64_t seed) {
  auto schema = readComponents("components.luau", source.components);
  if (!schema) return std::unexpected(std::move(schema).error());
  World world(*std::move(schema));
  world.random().state = seed;
  auto game = create(source, std::move(world));
  if (!game) return game;
  if (auto done = game->script_->start(); !done) return std::unexpected(std::move(done).error());
  return game;
}

Result<Game> Game::open(const GameSource& source, std::span<const std::byte> photo) {
  auto schema = readComponents("components.luau", source.components);
  if (!schema) return std::unexpected(std::move(schema).error());
  auto world = World::open(*std::move(schema), photo);
  if (!world) return std::unexpected(std::move(world).error());
  return create(source, *std::move(world));
}

Result<void> Game::step(const Input& input) {
  if (auto done = script_->step(input); !done) return done;
  world_->endStep();
  return {};
}

}  // namespace adam
