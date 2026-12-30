#pragma once
#include <cstdint>
#include <optional>

#include "app/folder.hpp"
#include "app/options.hpp"
#include "base/error.hpp"
#include "jogo/game.hpp"
#include "jogo/player.hpp"
#include "jogo/tape_reader.hpp"

namespace adam {

// A partida pedida na linha de comando: o jogo, a fita e onde parar.
struct Session {
  Game game;
  Tape tape;
  std::optional<std::uint64_t> end;  // vazio: até a pessoa fechar
};

[[nodiscard]] Result<Session> openSession(const Options& options, Folder& folder, const PlayerData& player);
[[nodiscard]] inline Result<void> step(Session& session) {
  return session.game.step(session.tape.at(session.game.world().frame()));
}

}  // namespace adam
