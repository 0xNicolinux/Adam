#include "app/agent.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <iostream>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "app/files.hpp"
#include "app/folder.hpp"
#include "app/keeper.hpp"
#include "app/navigator.hpp"
#include "app/options.hpp"
#include "app/picture.hpp"
#include "app/session.hpp"
#include "base/error.hpp"
#include "interface/interface.hpp"
#include "jogo/agent.hpp"
#include "jogo/controls.hpp"
#include "jogo/game.hpp"

namespace adam {
namespace {

void say(const std::string& line) {
  std::printf("%s\n", line.c_str());
  std::fflush(stdout);
}

class Table {
 public:
  Table(const Options& options, Folder& folder, Game& game, Keeper& keeper)
      : options_(options), folder_(folder), game_(game), keeper_(keeper) {}

  // Um erro daqui é da partida, que não pode continuar.
  // first: a entrada do primeiro passo, com o que as telas pediram.
  Result<void> walk(const Order& order, const Input& first, std::uint64_t& walked) {
    while (walked < order.steps) {
      // O pedido já foi conferido antes de andar.
      if (order.reached(game_.world()).value_or(false)) break;
      if (auto done = game_.step(walked == 0 ? first : order.input); !done) return done;
      ++walked;
      if (!picture_) continue;
      if (auto done = keeper_.keepStills(*picture_); !done) return done;
      if (auto done = picture_->follow(game_); !done) return done;
      // Uma foto que o jogo pediu é da cena deste passo, e não da próxima captura.
      if (!picture_->screens().waitsPicture()) continue;
      if (auto done = picture_->draw(game_.world(), options_.size); !done) return done;
    }
    return {};
  }

  Result<void> keep(const Order& order) {
    if (!order.save.empty()) {
      const auto photo = game_.photo();
      if (auto done = writeFile(pathOf(order.save), order.save, std::as_bytes(std::span(photo))); !done)
        return done;
    }
    return order.shot.empty() ? Result<void>{} : shoot(order.shot);
  }

  // Mexe na tela que está na frente como quem joga, pelo mesmo caminho da janela. O que ela pede vai para
  // input.
  Result<void> touch(const Order& order, Input& input) {
    if (!order.click && !order.point && order.press.empty()) return {};
    const auto picture = openPicture();
    if (!picture) return std::unexpected(picture.error());
    // O lugar de cada coisa só existe depois de desenhada.
    if (auto done = (*picture)->draw(game_.world(), options_.size); !done) return done;
    Interface& screens = (*picture)->screens();
    if (screens.front() == 0) return std::unexpected(Error{"não há tela aberta para press, click ou point"});
    if (const auto at = order.click ? order.click : order.point) {
      screens.point(at, false);
      screens.point(at, order.click.has_value());
      screens.point(at, false);
    }
    constexpr std::array<std::string_view, 5> keys = {"up", "down", "left", "right", "confirm"};
    const auto* const key = std::ranges::find(keys, order.press);
    if (key != keys.end()) screens.press(static_cast<MenuKey>(key - keys.begin()));
    for (auto& [name, value] : screens.take()) input.insert_or_assign(name, value);
    return {};
  }

 private:
  Result<Picture*> openPicture() {
    if (picture_) return &*picture_;
    auto opened = Picture::open(options_, folder_, game_.wave(), nullptr, handsOf(game_));
    if (!opened) return std::unexpected(opened.error());
    if (auto done = keeper_.keepStills(*opened); !done) return std::unexpected(done.error());
    if (auto done = opened->follow(game_); !done) return std::unexpected(done.error());
    return &picture_.emplace(*std::move(opened));
  }

  Result<void> shoot(const std::string& file) {
    const auto picture = openPicture();
    if (!picture) return std::unexpected(picture.error());
    if (auto done = (*picture)->settle(game_.world(), options_.size); !done) return done;
    return (*picture)->save(game_.world(), options_.size, file);
  }

  const Options& options_;
  Folder& folder_;
  Game& game_;
  Keeper& keeper_;
  std::optional<Picture> picture_;  // só abre a placa quando pedem a primeira imagem
};

}  // namespace

Result<void> runAgent(const Options& options) {
  Folder folder(options.game, options.packed);
  auto keeper = Keeper::open(options.player);
  if (!keeper) return std::unexpected(keeper.error());
  auto session = openSession(options, folder, keeper->data());
  if (!session) return std::unexpected(session.error());
  Game& game = session->game;
  Table table(options, folder, game, *keeper);
  std::string line;
  while (std::getline(std::cin, line)) {
    if (line.find_first_not_of(" \t\r") == std::string::npos) continue;
    const auto order = Order::read(line);
    if (!order) {
      say(answerTo(order.error()));
      continue;
    }
    // Um nome errado aparece antes de a partida andar.
    if (const auto tried = order->reached(game.world()); !tried) {
      say(answerTo(tried.error()));
      continue;
    }
    Input first = order->input;
    if (const auto touched = table.touch(*order, first); !touched) {
      say(answerTo(touched.error()));
      continue;
    }
    std::uint64_t walked = 0;
    if (auto done = table.walk(*order, first, walked); !done) {
      say(answerTo(done.error()));
      return done;
    }
    const auto kept = table.keep(*order);
    say(kept ? order->answer(game.world(), walked) : answerTo(kept.error()));
  }
  return keeper->save(game.world());
}

}  // namespace adam
