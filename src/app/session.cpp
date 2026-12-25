#include "app/session.hpp"

#include <cstdint>
#include <expected>
#include <filesystem>
#include <format>
#include <optional>
#include <span>
#include <utility>

#include "app/files.hpp"
#include "app/options.hpp"
#include "base/error.hpp"
#include "jogo/game.hpp"
#include "jogo/tape_reader.hpp"

namespace adam {
namespace {

Result<Game> openGame(const Options& options) {
  const auto folder = pathOf(options.game);
  auto components = readFile(folder / "components.luau", "components.luau");
  if (!components) return std::unexpected(std::move(components).error());
  auto rules = readFile(folder / "game.luau", "game.luau");
  if (!rules) return std::unexpected(std::move(rules).error());
  GameSource source{.components = *std::move(components), .rules = *std::move(rules)};
  for (const auto& [name, target] :
       {std::pair{"wave.luau", &source.wave}, std::pair{"controls.luau", &source.controls}}) {
    if (!std::filesystem::exists(folder / name)) continue;
    auto text = readFile(folder / name, name);
    if (!text) return std::unexpected(std::move(text).error());
    *target = *std::move(text);
  }
  const auto threads = static_cast<unsigned>(options.threads);
  if (options.load.empty()) return Game::start(source, options.seed, threads);
  const auto photo = readFile(pathOf(options.load), options.load);
  if (!photo) return std::unexpected(photo.error());
  auto game = Game::open(source, std::as_bytes(std::span(*photo)), threads);
  if (!game && game.error().file.empty()) return std::unexpected(Error{game.error().message, options.load});
  return game;
}

}  // namespace

Result<Session> openSession(const Options& options) {
  Tape tape;
  std::optional<std::uint64_t> end = options.steps;
  if (!options.tape.empty()) {
    const auto text = readFile(pathOf(options.tape), options.tape);
    if (!text) return std::unexpected(text.error());
    auto read = Tape::read(options.tape, *text);
    if (!read) return std::unexpected(std::move(read).error());
    tape = *std::move(read);
    if (!end) end = tape.steps();
  }
  auto game = openGame(options);
  if (!game) return std::unexpected(std::move(game).error());
  if (end && game->world().frame() > *end) {
    return std::unexpected(
        Error{std::format("a foto é do quadro {}, depois do fim ({})", game->world().frame(), *end)});
  }
  return Session{.game = *std::move(game), .tape = std::move(tape), .end = end};
}

}  // namespace adam
