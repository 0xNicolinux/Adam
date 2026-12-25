#include "app/headless.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <iterator>
#include <span>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "app/options.hpp"
#include "base/error.hpp"
#include "base/hash.hpp"
#include "jogo/game.hpp"
#include "jogo/tape_reader.hpp"

namespace adam {
namespace {

namespace fs = std::filesystem;

// Os argumentos chegam em UTF-8.
fs::path pathOf(const std::string& text) { return {std::u8string(text.begin(), text.end())}; }

Result<std::string> readFile(const fs::path& path, const std::string& name) {
  std::ifstream file(path, std::ios::binary);
  if (!file) return std::unexpected(Error{"não consegui abrir", name});
  std::string text{std::istreambuf_iterator<char>(file), {}};
  if (file.bad()) return std::unexpected(Error{"não consegui ler", name});
  return text;
}

// Grava ao lado e troca no fim: uma queda no meio não estraga a foto anterior.
Result<void> writeFile(const fs::path& path, const std::string& name, std::span<const std::byte> bytes) {
  fs::path partial = path;
  partial += ".parte";
  std::ofstream file(partial, std::ios::binary);
  file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
  file.close();
  std::error_code code;
  if (file) fs::rename(partial, path, code);
  if (!file || code) return std::unexpected(Error{"não consegui gravar", name});
  return {};
}

Result<Game> openGame(const Options& options) {
  const fs::path folder = pathOf(options.game);
  auto components = readFile(folder / "components.luau", "components.luau");
  if (!components) return std::unexpected(std::move(components).error());
  auto rules = readFile(folder / "game.luau", "game.luau");
  if (!rules) return std::unexpected(std::move(rules).error());
  const GameSource source{.components = *std::move(components), .rules = *std::move(rules)};
  const auto threads = static_cast<unsigned>(options.threads);
  if (options.load.empty()) return Game::start(source, options.seed, threads);
  const auto photo = readFile(pathOf(options.load), options.load);
  if (!photo) return std::unexpected(photo.error());
  auto game = Game::open(source, std::as_bytes(std::span(*photo)), threads);
  if (!game && game.error().file.empty()) return std::unexpected(Error{game.error().message, options.load});
  return game;
}

// O que foi pedido para depois de cada quadro.
Result<void> report(const Options& options, const Game& game, bool last) {
  const std::uint64_t frame = game.world().frame();
  const bool save = last && !options.save.empty();
  if (!options.hashes && options.photos.empty() && !save) return {};
  const std::vector<std::byte> photo = game.photo();
  if (options.hashes) std::printf("%s\n", std::format("{} {:016x}", frame, hashBytes(photo)).c_str());
  if (!options.photos.empty()) {
    const std::string name = std::format("{:06}.foto", frame);
    if (auto done = writeFile(pathOf(options.photos) / name, name, photo); !done) return done;
  }
  return save ? writeFile(pathOf(options.save), options.save, photo) : Result<void>{};
}

}  // namespace

Result<void> runHeadless(const Options& options) {
  Tape tape;
  if (!options.tape.empty()) {
    const auto text = readFile(pathOf(options.tape), options.tape);
    if (!text) return std::unexpected(text.error());
    auto read = Tape::read(options.tape, *text);
    if (!read) return std::unexpected(std::move(read).error());
    tape = *std::move(read);
  }
  if (!options.photos.empty()) {
    std::error_code code;
    fs::create_directories(pathOf(options.photos), code);
    if (code) return std::unexpected(Error{"não consegui criar a pasta", options.photos});
  }
  auto game = openGame(options);
  if (!game) return std::unexpected(std::move(game).error());

  const std::uint64_t end = options.steps.value_or(tape.steps());
  if (game->world().frame() > end) {
    return std::unexpected(
        Error{std::format("a foto é do quadro {}, depois do fim ({})", game->world().frame(), end)});
  }
  while (true) {
    const bool last = game->world().frame() == end;
    if (auto done = report(options, *game, last); !done) return done;
    if (last) return {};
    if (auto done = game->step(tape.at(game->world().frame())); !done) return done;
  }
}

}  // namespace adam
