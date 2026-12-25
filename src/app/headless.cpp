#include "app/headless.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "app/files.hpp"
#include "app/options.hpp"
#include "app/picture.hpp"
#include "app/session.hpp"
#include "base/error.hpp"
#include "base/hash.hpp"
#include "estado/world.hpp"
#include "jogo/game.hpp"

namespace adam {
namespace {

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

// Cada imagem soma as anteriores: antes da pedida, desenha estes quadros para ela sair como na janela.
constexpr std::uint64_t leadIn = 16;

Result<void> capture(const Options& options, Picture& picture, const World& world, std::uint64_t left) {
  if (!options.shots.empty()) {
    const std::string file = std::format("{}/{:06}.png", options.shots, world.frame());
    if (auto done = picture.save(world, options.size, file); !done) return done;
  }
  if (options.shot.empty()) return {};
  if (left == 0) return picture.save(world, options.size, options.shot);
  return options.shots.empty() && left <= leadIn ? picture.draw(world, options.size) : Result<void>{};
}

Result<void> makeFolder(const std::string& folder) {
  std::error_code code;
  if (!folder.empty()) std::filesystem::create_directories(pathOf(folder), code);
  if (code) return std::unexpected(Error{"não consegui criar a pasta", folder});
  return {};
}

}  // namespace

Result<void> runHeadless(const Options& options) {
  if (auto done = makeFolder(options.photos); !done) return done;
  if (auto done = makeFolder(options.shots); !done) return done;
  auto session = openSession(options);
  if (!session) return std::unexpected(session.error());
  // Só abre a placa de vídeo quem pediu imagem.
  std::optional<Picture> picture;
  if (!options.shot.empty() || !options.shots.empty()) {
    auto opened = Picture::open(options, session->game.wave(), nullptr);
    if (!opened) return std::unexpected(opened.error());
    picture = *std::move(opened);
  }
  while (true) {
    const World& world = session->game.world();
    const std::uint64_t end = session->end.value_or(0);
    const std::uint64_t left = end - std::min(end, world.frame());
    const bool last = left == 0;
    if (auto done = report(options, session->game, last); !done) return done;
    if (picture) {
      if (auto done = capture(options, *picture, world, left); !done) return done;
    }
    if (last) return {};
    if (auto done = step(*session); !done) return done;
  }
}

}  // namespace adam
