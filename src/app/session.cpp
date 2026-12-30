#include "app/session.hpp"

#include <cstdint>
#include <expected>
#include <format>
#include <optional>
#include <span>
#include <utility>

#include "app/files.hpp"
#include "app/folder.hpp"
#include "app/options.hpp"
#include "base/error.hpp"
#include "jogo/controls.hpp"
#include "jogo/game.hpp"
#include "jogo/player.hpp"
#include "jogo/tape_reader.hpp"
#include "plataforma/buttons.hpp"

namespace adam {
namespace {

Result<Game> openGame(const Options& options, Folder& folder, const PlayerData& player) {
  const auto source = folder.readSource();
  if (!source) return std::unexpected(source.error());
  const auto threads = threadsFor(options);
  if (options.load.empty()) return Game::start(*source, options.seed, threads, &player);
  const auto photo = readFile(pathOf(options.load), options.load);
  if (!photo) return std::unexpected(photo.error());
  auto game = Game::open(*source, std::as_bytes(std::span(*photo)), threads);
  if (!game && game.error().file.empty()) return std::unexpected(Error{game.error().message, options.load});
  return game;
}

}  // namespace

Result<Session> openSession(const Options& options, Folder& folder, const PlayerData& player) {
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
  auto game = openGame(options, folder, player);
  if (!game) return std::unexpected(std::move(game).error());
  if (auto done = checkControls(game->controls(), Buttons::known); !done)
    return std::unexpected(std::move(done).error());
  if (end && game->world().frame() > *end) {
    return std::unexpected(
        Error{std::format("a foto é do quadro {}, depois do fim ({})", game->world().frame(), *end)});
  }
  return Session{.game = *std::move(game), .tape = std::move(tape), .end = end};
}

}  // namespace adam
