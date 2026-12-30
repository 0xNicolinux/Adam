#include "app/check.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <filesystem>
#include <format>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "app/files.hpp"
#include "app/folder.hpp"
#include "app/navigator.hpp"
#include "app/options.hpp"
#include "app/picture.hpp"
#include "app/session.hpp"
#include "app/types.hpp"
#include "base/error.hpp"
#include "base/hash.hpp"
#include "estado/world.hpp"
#include "jogo/game.hpp"
#include "jogo/library.hpp"
#include "jogo/player.hpp"

namespace adam {
namespace {

// Sem fita nenhuma, o jogo anda sozinho por dez segundos.
constexpr std::uint64_t blankSteps = 600;
// A foto inteira a cada tantos quadros já mostra uma partida que se repete diferente.
constexpr std::uint64_t compareEvery = 10;

class Report {
 public:
  void good(const std::string& what) { std::printf("certo  %s\n", what.c_str()); }
  void bad(const std::string& what) {
    std::printf("ERRO   %s\n", what.c_str());
    ++wrong_;
  }
  [[nodiscard]] int wrong() const { return wrong_; }

 private:
  int wrong_ = 0;
};

// Os arquivos com esse fim, com o nome a partir da pasta do jogo, em ordem.
std::vector<std::string> filesEnding(const std::filesystem::path& root, std::string_view ending) {
  std::vector<std::string> out;
  std::error_code code;
  std::filesystem::recursive_directory_iterator at(root, code);
  for (; !code && at != std::filesystem::recursive_directory_iterator(); at.increment(code)) {
    const std::u8string whole = at->path().lexically_relative(root).generic_u8string();
    std::string name(whole.begin(), whole.end());
    if (at->path().filename().u8string().starts_with(u8'.')) {
      if (at->is_directory(code)) at.disable_recursion_pending();
    } else if (name.ends_with(ending)) {
      out.push_back(std::move(name));
    }
  }
  std::ranges::sort(out);
  return out;
}

class Checker {
 public:
  Checker(const Options& options, Folder& folder) : options_(options), folder_(folder) {}

  // Um erro é da partida: vale para esta fita, e as outras continuam.
  Result<std::string> play(const std::string& tape) {
    Options own = options_;
    if (tape.empty()) {
      own.steps = blankSteps;
    } else {
      const std::u8string file = (folder_.path() / pathOf(tape)).u8string();
      own.tape.assign(file.begin(), file.end());
    }
    auto session = openSession(own, folder_, PlayerData{});
    if (!session) return std::unexpected(session.error());
    putTypes(folder_, session->game);
    const std::uint64_t end = session->end.value_or(0);
    std::map<std::uint64_t, std::uint64_t> marks;
    std::vector<std::byte> middle;
    std::string unmet;
    if (auto done = openPicture(session->game); !done) return std::unexpected(done.error());
    while (true) {
      const World& world = session->game.world();
      const std::uint64_t frame = world.frame();
      auto gap = session->tape.unmet(world);
      if (!gap) return std::unexpected(gap.error());
      if (unmet.empty()) unmet = *std::move(gap);
      if (frame == end / 2) middle = session->game.photo();
      if (frame >= end / 2 && (frame % compareEvery == 0 || frame == end))
        marks[frame] = hashBytes(session->game.photo());
      if (auto done = shoot(tape, session->game, end); !done) return std::unexpected(done.error());
      if (frame >= end) break;
      if (auto done = step(*session); !done) return std::unexpected(done.error());
    }
    if (!unmet.empty()) return std::unexpected(Error{unmet});
    if (auto done = repeat(own, *session, middle, marks); !done) return std::unexpected(done.error());
    return std::format("{} quadros, {} conferidos, e a metade final se repete igual", end,
                       session->tape.expectations());
  }

  Result<void> scene(const Game& game, const std::string& name) {
    const auto needs = game.needsOf(name);
    if (!needs) return std::unexpected(needs.error());
    const auto inside = [&](const Error& error) {
      return std::unexpected(Error{std::format("{}: {}", name, error.text())});
    };
    std::vector<std::string> models = needs->models;
    for (const SceneNeeds::Shaped& body : needs->solids)
      models.push_back(body.solid.substr(0, body.solid.find('#')));
    for (const std::string& model : models) {
      if (!Library::isFile(model)) continue;
      if (const auto read = folder_.library().model(model); !read) return inside(read.error());
    }
    for (const auto* const files : {&needs->scenes, &needs->images, &needs->reliefs}) {
      for (const std::string& file : *files) {
        if (const auto read = folder_.read(file); !read) return inside(read.error());
      }
    }
    return {};
  }

 private:
  Result<void> openPicture(Game& game) {
    picture_.reset();
    if (options_.shots.empty()) return {};
    auto opened = Picture::open(options_, folder_, game.wave(), nullptr, handsOf(game));
    if (!opened) return std::unexpected(opened.error());
    picture_ = *std::move(opened);
    return {};
  }

  Result<void> shoot(const std::string& tape, const Game& game, std::uint64_t end) {
    if (!picture_) return {};
    const World& world = game.world();
    if (auto done = picture_->follow(game); !done) return done;
    const std::array<std::uint64_t, 3> at = {0, end / 2, end};
    const auto found = std::ranges::find(at, world.frame());
    if (found == at.end()) return {};
    if (auto done = picture_->settle(world, options_.size); !done) return done;
    const std::string stem = tape.empty() ? "parado" : pathOf(tape).stem().string();
    return picture_->save(world, options_.size,
                          std::format("{}/{}-{}.png", options_.shots, stem, found - at.begin() + 1));
  }

  Result<void> repeat(const Options& own, const Session& played, const std::vector<std::byte>& middle,
                      const std::map<std::uint64_t, std::uint64_t>& marks) {
    const auto source = folder_.readSource();
    if (!source) return std::unexpected(source.error());
    auto again = Game::open(*source, middle, threadsFor(own));
    if (!again) return std::unexpected(again.error());
    while (true) {
      const std::uint64_t frame = again->world().frame();
      const auto mark = marks.find(frame);
      if (mark != marks.end() && mark->second != hashBytes(again->photo())) {
        return std::unexpected(Error{std::format(
            "a partida se repete diferente a partir do quadro {}: algo que muda não está no estado, como uma "
            "variável solta nas regras",
            frame)});
      }
      if (frame >= marks.rbegin()->first) return {};
      if (auto done = again->step(played.tape.at(frame)); !done) return done;
    }
  }

  const Options& options_;
  Folder& folder_;
  std::optional<Picture> picture_;
};

}  // namespace

Result<void> runCheck(const Options& options) {
  if (auto done = makeFolder(options.shots); !done) return done;
  Folder folder(options.game, options.packed);
  Checker checker(options, folder);
  Report report;
  std::vector<std::string> tapes = filesEnding(folder.path() / "tapes", ".jsonl");
  for (std::string& tape : tapes) tape.insert(0, "tapes/");
  const bool blank = tapes.empty();
  if (blank) tapes.emplace_back();
  for (const std::string& tape : tapes) {
    const std::string name = blank ? "sem fita em tapes/, parado" : tape;
    if (const auto done = checker.play(tape); done) {
      report.good(std::format("{}: {}", name, *done));
    } else {
      // O erro de um expect já diz a fita, com a pasta inteira.
      const std::string text = done.error().text();
      const auto own = blank ? std::string::npos : text.find(tape);
      report.bad(own == std::string::npos ? std::format("{}: {}", name, text) : text.substr(own));
    }
  }
  const std::vector<std::string> scenes = filesEnding(folder.path(), ".scene.luau");
  if (!scenes.empty()) {
    const auto session = openSession(options, folder, PlayerData{});
    if (!session) return std::unexpected(session.error());
    for (const std::string& scene : scenes) {
      if (const auto done = checker.scene(session->game, scene); done) {
        report.good(scene);
      } else {
        report.bad(done.error().text());
      }
    }
  }
  if (report.wrong() == 0) return {};
  return std::unexpected(Error{report.wrong() == 1 ? "uma falha" : std::format("{} falhas", report.wrong())});
}

}  // namespace adam
