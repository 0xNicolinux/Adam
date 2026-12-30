#include "app/headless.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <format>
#include <iterator>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "app/files.hpp"
#include "app/folder.hpp"
#include "app/inspector.hpp"
#include "app/keeper.hpp"
#include "app/loader.hpp"
#include "app/navigator.hpp"
#include "app/opening.hpp"
#include "app/options.hpp"
#include "app/picture.hpp"
#include "app/session.hpp"
#include "app/trace.hpp"
#include "base/error.hpp"
#include "base/hash.hpp"
#include "base/meter.hpp"
#include "estado/world.hpp"
#include "interface/interface.hpp"
#include "jogo/game.hpp"
#include "som/sound.hpp"
#include "som/sound_writer.hpp"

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

Result<void> capture(const Options& options, Picture& picture, const World& world, std::uint64_t left,
                     std::uint64_t frame) {
  if (!options.shots.empty()) {
    const std::string file = std::format("{}/{:06}.png", options.shots, frame);
    if (auto done = picture.save(world, options.size, file); !done) return done;
  }
  // Só para medir, desenha tudo sem gravar.
  if (options.shot.empty())
    return options.times || !options.trace.empty() ? picture.draw(world, options.size) : Result<void>{};
  if (left == 0) return picture.save(world, options.size, options.shot);
  const bool draws = left <= Picture::leadIn || picture.screens().waitsPicture();
  return options.shots.empty() && draws ? picture.draw(world, options.size) : Result<void>{};
}

// A abertura como a janela a mostra, um quadro dela por passo.
Result<void> filmOpening(const Options& options, Session& session, Picture* picture, Sound* sound) {
  const World& world = session.game.world();
  if (sound != nullptr) {
    if (auto done = sound->lead(world, Opening::sound()); !done) return done;
  }
  const std::uint64_t last = options.opening.value_or(0);
  std::vector<float> heard;
  for (std::uint64_t frame = 0;; ++frame) {
    const auto time = static_cast<float>(frame);
    if (picture != nullptr) {
      if (auto done = picture->follow(session.game); !done) return done;
      if (auto done = picture->cover(time < Opening::whole ? std::optional(time) : std::nullopt); !done)
        return done;
      if (auto done = capture(options, *picture, world, last - frame, frame); !done) return done;
    }
    if (frame == last) break;
    if (sound != nullptr) {
      if (time >= Opening::enter) {
        if (auto done = sound->follow(world); !done) return done;
      }
      std::ranges::copy(sound->next(), std::back_inserter(heard));
    }
    if (time < Opening::enter) continue;
    if (auto done = session.game.step({}); !done) return done;
  }
  if (picture != nullptr && options.times) {
    if (auto done = picture->printTimes(session.game.meter()); !done) return done;
  }
  return sound != nullptr ? writeFile(pathOf(options.sound), options.sound, writeSound(heard))
                          : Result<void>{};
}

}  // namespace

Result<void> runHeadless(const Options& options) {
  if (auto done = makeFolder(options.photos); !done) return done;
  if (auto done = makeFolder(options.shots); !done) return done;
  Folder folder(options.game, options.packed);
  auto keeper = Keeper::open(options.player);
  if (!keeper) return std::unexpected(keeper.error());
  auto session = openSession(options, folder, keeper->data());
  if (!session) return std::unexpected(session.error());
  // Só abre a placa de vídeo quem pediu imagem.
  std::optional<Picture> picture;
  if (!options.shot.empty() || !options.shots.empty() || options.times || !options.trace.empty()) {
    auto opened = Picture::open(options, folder, session->game.wave(), nullptr, handsOf(session->game));
    if (!opened) return std::unexpected(opened.error());
    picture = *std::move(opened);
  }
  Inspector inspector;
  if (!options.inspect.empty()) inspector.open(options.inspect);
  std::optional<Sound> sound;
  std::vector<float> heard;
  if (!options.sound.empty()) {
    sound.emplace([&folder](const std::string& name) { return folder.read(name); }, false);
  }
  if (options.opening)
    return filmOpening(options, *session, picture ? &*picture : nullptr, sound ? &*sound : nullptr);
  Loader loader(session->game, picture ? &*picture : nullptr, sound ? &*sound : nullptr, folder);
  Trace trace(options.trace);
  auto next = std::chrono::steady_clock::now();
  while (true) {
    // Correndo, os arquivos não teriam tempo de chegar antes da hora deles, como têm na janela.
    const auto wait = [&next, &options] {
      next = std::max(next + std::chrono::microseconds(1'000'000 / options.rate),
                      std::chrono::steady_clock::now());
      std::this_thread::sleep_until(next);
    };
    if (trace.wanted()) wait();
    const World& world = session->game.world();
    const std::uint64_t end = session->end.value_or(0);
    const std::uint64_t left = end - std::min(end, world.frame());
    const bool last = left == 0;
    if (auto done = report(options, session->game, last); !done) return done;
    if (picture) {
      if (auto done = keeper->keepStills(*picture); !done) return done;
      if (auto done = picture->follow(session->game); !done) return done;
      inspector.show(session->game, *picture);
      // Uma tela rápida mostra vários quadros por passo, cada um mais perto do novo.
      const std::uint64_t times = trace.wanted() ? options.rate / 60 : 1;
      for (std::uint64_t i = 1; i < times; ++i) {
        const float part = static_cast<float>(i) / static_cast<float>(times);
        if (auto done = picture->draw(world, options.size, part, i > 1); !done) return done;
        trace.frame(session->game, *picture);
        wait();
      }
      if (auto done = capture(options, *picture, world, left, world.frame()); !done) return done;
      trace.frame(session->game, *picture);
    }
    if (sound && !last) {
      if (auto done = sound->follow(world); !done) return done;
      std::ranges::copy(sound->next(), std::back_inserter(heard));
    }
    if (last) {
      if (sound) {
        if (auto done = writeFile(pathOf(options.sound), options.sound, writeSound(heard)); !done)
          return done;
      }
      if (auto done = keeper->save(world); !done) return done;
      if (auto done = trace.save(); !done) return done;
      return picture && options.times ? picture->printTimes(session->game.meter()) : Result<void>{};
    }
    if (auto done = step(*session); !done) return done;
    const Meter::Lap lap(trace.meter(), "carregador");
    loader.follow();
  }
}

}  // namespace adam
