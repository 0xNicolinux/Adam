#include "app/headless.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <filesystem>
#include <format>
#include <string>
#include <system_error>
#include <vector>

#include "app/files.hpp"
#include "app/options.hpp"
#include "app/picture.hpp"
#include "app/session.hpp"
#include "base/error.hpp"
#include "base/hash.hpp"
#include "jogo/game.hpp"

namespace adam {
namespace {

// O que foi pedido para depois de cada quadro.
Result<void> report(const Options& options, const Game& game, bool last) {
  const std::uint64_t frame = game.world().frame();
  const bool save = last && !options.save.empty();
  if (!options.hashes && options.photos.empty() && !save && (!last || options.shot.empty())) return {};
  const std::vector<std::byte> photo = game.photo();
  if (options.hashes) std::printf("%s\n", std::format("{} {:016x}", frame, hashBytes(photo)).c_str());
  if (!options.photos.empty()) {
    const std::string name = std::format("{:06}.foto", frame);
    if (auto done = writeFile(pathOf(options.photos) / name, name, photo); !done) return done;
  }
  if (last && !options.shot.empty()) {
    auto picture = Picture::open(options, nullptr);
    if (!picture) return std::unexpected(picture.error());
    if (auto done = picture->save(game.world(), options.size, options.shot); !done) return done;
  }
  return save ? writeFile(pathOf(options.save), options.save, photo) : Result<void>{};
}

}  // namespace

Result<void> runHeadless(const Options& options) {
  if (!options.photos.empty()) {
    std::error_code code;
    std::filesystem::create_directories(pathOf(options.photos), code);
    if (code) return std::unexpected(Error{"não consegui criar a pasta", options.photos});
  }
  auto session = openSession(options);
  if (!session) return std::unexpected(session.error());
  while (true) {
    const bool last = session->game.world().frame() >= session->end.value_or(0);
    if (auto done = report(options, session->game, last); !done) return done;
    if (last) return {};
    if (auto done = step(*session); !done) return done;
  }
}

}  // namespace adam
