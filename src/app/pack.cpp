#include "app/pack.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <expected>
#include <filesystem>
#include <format>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "app/files.hpp"
#include "app/folder.hpp"
#include "app/icon.hpp"
#include "app/mentions.hpp"
#include "app/navigator.hpp"
#include "app/options.hpp"
#include "app/picture.hpp"
#include "app/session.hpp"
#include "app/shaders.hpp"
#include "base/error.hpp"
#include "base/image.hpp"
#include "base/png.hpp"
#include "estado/world.hpp"
#include "jogo/compile.hpp"
#include "jogo/game.hpp"
#include "jogo/player.hpp"
#include "jogo/scenes.hpp"
#include "plataforma/program.hpp"
#include "render/preparer.hpp"
#include "render/shrink.hpp"

namespace adam {
namespace {

namespace fs = std::filesystem;

constexpr unsigned char licenseBytes[] = {
#embed "licencas.txt"
};
constexpr unsigned char shortcutLinux[] = {
#embed "atalho.sh"
};
constexpr unsigned char shortcutWindows[] = {
#embed "atalho.bat"
};
constexpr const char* inside = "jogo";

// O que é de quem faz o jogo, e não de quem joga.
bool stays(const fs::path& path) {
  const std::u8string name = path.filename().u8string();
  if (name.starts_with(u8'.')) return true;
  const std::string text(name.begin(), name.end());
  constexpr std::array<std::string_view, 3> names = {"tapes", "brief.json", "README.md"};
  constexpr std::array<std::string_view, 5> endings = {".py", ".blend", ".blend1", ".psd", ".kra"};
  return std::ranges::contains(names, text) ||
         std::ranges::any_of(endings, [&](std::string_view ending) { return text.ends_with(ending); });
}

Result<void> copyFiles(const fs::path& from, const fs::path& to) {
  std::error_code code;
  fs::create_directories(to, code);
  for (const auto& entry : fs::directory_iterator(from, code)) {
    if (stays(entry.path())) continue;
    const fs::path target = to / entry.path().filename();
    if (entry.is_directory()) {
      if (auto done = copyFiles(entry.path(), target); !done) return done;
    } else {
      fs::copy_file(entry.path(), target, code);
    }
    if (code) break;
  }
  if (!code) return {};
  const std::u8string name = from.u8string();
  return std::unexpected(Error{"não consegui copiar o jogo: " + code.message(), {name.begin(), name.end()}});
}

void letRun(const fs::path& path) {
  std::error_code code;
  fs::permissions(path, fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec,
                  fs::perm_options::add, code);
}

// No Windows, um programa de terminal abriria uma janela preta junto com o jogo. O tipo é um número no
// cabeçalho do executável: 3 é de terminal, 2 é de janela.
void hideTerminal(std::string& program) {
  constexpr std::size_t whereHeader = 0x3C;
  std::uint32_t header = 0;
  if (!program.starts_with("MZ") || program.size() < whereHeader + sizeof(header)) return;
  std::memcpy(&header, &program[whereHeader], sizeof(header));
  const std::size_t kind = std::size_t{header} + 24 + 68;
  if (kind < program.size() && program[kind] == 3) program[kind] = 2;
}

// O texto pode ter passado por um computador que troca o fim das linhas: cada sistema só entende o seu.
Result<void> writeShortcut(const fs::path& root, bool windows) {
  const std::string_view text =
      windows ? std::string_view(reinterpret_cast<const char*>(shortcutWindows), sizeof(shortcutWindows))
              : std::string_view(reinterpret_cast<const char*>(shortcutLinux), sizeof(shortcutLinux));
  std::string out;
  for (const char c : text) {
    if (c == '\n' && windows) out += '\r';
    if (c != '\r') out += c;
  }
  const std::string file = windows ? "criar atalho.bat" : "criar atalho.sh";
  if (auto done = writeFile(root / pathOf(file), file, std::as_bytes(std::span(out))); !done) return done;
  if (!windows) letRun(root / pathOf(file));
  return {};
}

Result<void> iconInto(std::string& program, const fs::path& game) {
  std::error_code code;
  if (!fs::exists(game / "icon.png", code)) return {};
  const auto png = readFile(game / "icon.png", "icon.png");
  if (!png) return std::unexpected(png.error());
  const auto icon = readPng(std::as_bytes(std::span(*png)));
  if (!icon) return std::unexpected(Error{icon.error().message, "icon.png"});
  return putIcon(program, *icon);
}

Result<void> copyProgram(const Options& options, const fs::path& root, const std::string& name) {
  const std::string from = options.with.empty() ? options.program : options.with;
  auto bytes = readFile(pathOf(from), from);
  if (!bytes) return std::unexpected(std::move(bytes).error());
  const bool windows = bytes->starts_with("MZ");
  hideTerminal(*bytes);
  if (auto done = iconInto(*bytes, root / inside); !done) return done;
  const std::string file = windows ? name + ".exe" : name;
  if (auto done = writeFile(root / pathOf(file), file, std::as_bytes(std::span(*bytes))); !done) return done;
  letRun(root / pathOf(file));
  return writeShortcut(root, windows);
}

std::vector<std::string> allFiles(const fs::path& root) {
  std::vector<std::string> out;
  std::error_code code;
  for (const auto& entry : fs::recursive_directory_iterator(root, code)) {
    if (!entry.is_regular_file()) continue;
    const std::u8string name = entry.path().lexically_relative(root).generic_u8string();
    out.emplace_back(name.begin(), name.end());
  }
  std::ranges::sort(out);
  return out;
}

// Regras, cenas, mapas e textos deixam de ser texto. É para o jogo não ir aberto, e não uma tranca.
Result<void> compileFiles(const fs::path& game) {
  for (const std::string& name : allFiles(game)) {
    if (!name.ends_with(".luau")) continue;
    const fs::path path = game / pathOf(name);
    const auto source = readFile(path, name);
    if (!source) return std::unexpected(source.error());
    const auto made = compileRules(name, *source, citationsOf(*source));
    if (!made) return std::unexpected(made.error());
    if (auto done = writeFile(path, name, std::as_bytes(std::span(*made))); !done) return done;
  }
  return {};
}

void prepareImages(const SceneNeeds& needs, Preparer& images) {
  for (const std::string& name : needs.images) images.prepareTexture({name, Meaning::color});
  for (const std::string& name : needs.reliefs) images.prepareTexture({name, Meaning::relief});
  for (const std::string& name : needs.finishes) images.prepareTexture({name, Meaning::finish});
  for (const std::string& name : needs.arounds) images.prepareTexture({name, Meaning::around});
}

// Deixa pronto, em jogo/.adam, o que demoraria no computador de quem joga.
Result<void> prepare(const Options& options, const fs::path& game) {
  const std::u8string text = game.u8string();
  Options own = options;
  own.game.assign(text.begin(), text.end());
  Folder folder(own.game, true);
  // Antes de tudo: sem isto o jogo empacotado não abriria.
  const auto make = shaderMaker(folder);
  const std::vector<std::string> files = allFiles(game);
  for (const std::string& name : files) {
    if (!name.ends_with(".slang")) continue;
    const auto source = folder.read(name);
    if (!source || !hasHooks(*source)) continue;  // só é incluído por outros
    if (const auto made = make(name); !made) return std::unexpected(made.error());
  }
  std::vector<std::string> tapes;
  std::error_code code;
  for (const auto& entry : fs::directory_iterator(pathOf(options.game) / "tapes", code)) {
    const std::u8string tape = entry.path().u8string();
    if (entry.path().extension() == ".jsonl") tapes.emplace_back(tape.begin(), tape.end());
  }
  std::ranges::sort(tapes);
  if (tapes.empty()) tapes.emplace_back();
  for (const std::string& tape : tapes) {
    own.tape = tape;
    if (tape.empty()) own.steps = 60;
    auto session = openSession(own, folder, PlayerData{});
    if (!session) return std::unexpected(session.error());
    auto picture = Picture::open(own, folder, session->game.wave(), nullptr, handsOf(session->game));
    if (!picture) return std::unexpected(picture.error());
    for (const std::string& name : files) {
      if (name.ends_with(".glb")) picture->preparer().prepareModel(name);
      if (!name.ends_with(".scene.luau")) continue;
      const auto needs = session->game.needsOf(name);
      if (!needs) return std::unexpected(needs.error());
      prepareImages(*needs, picture->preparer());
    }
    if (const auto rules = folder.read("game.luau")) {
      const auto read = [&folder](const std::string& name) { return folder.read(name); };
      const auto list = [&folder](const std::string& pattern) { return folder.matching(pattern); };
      prepareImages(mentionsOf(*rules, read, list).needs, picture->preparer());
    }
    // Um nome que as regras montam só se conhece jogando.
    constexpr std::uint64_t drawEvery = 15;
    while (true) {
      const World& world = session->game.world();
      if (auto done = picture->follow(session->game); !done) return done;
      const bool last = world.frame() >= session->end.value_or(0);
      if (last || world.frame() % drawEvery == 0) {
        if (auto done = picture->draw(world, Extent{.width = 640, .height = 360}); !done) return done;
      }
      if (last) break;
      if (auto done = step(*session); !done) return done;
    }
  }
  return {};
}

}  // namespace

Result<void> packGame(const Options& options) {
  std::error_code code;
  const fs::path root = pathOf(options.pack);
  if (fs::exists(root, code) && !fs::is_empty(root, code)) {
    return std::unexpected(Error{"a pasta já existe e não está vazia", options.pack});
  }
  const std::string name = options.name.empty() ? Folder(options.game).name() : options.name;
  if (name.find_first_of("/\\:*?\"<>|") != std::string::npos) {
    return std::unexpected(
        Error{"o nome do jogo também é o do arquivo: ele não pode ter / \\ : * ? \" < > |"});
  }
  const fs::path game = root / inside;
  if (auto done = copyFiles(pathOf(options.game), game); !done) return done;
  if (auto done = compileFiles(game); !done) return done;
  if (auto done = prepare(options, game); !done) return done;
  if (auto done = writeFile(game / ".adam" / "name", "name", std::as_bytes(std::span(name))); !done)
    return done;
  if (auto done = copyProgram(options, root, name); !done) return done;
  const std::string licenses = licensesText();
  if (auto done = writeFile(root / "licencas.txt", "licencas.txt", std::as_bytes(std::span(licenses))); !done)
    return done;
  std::printf("%s\n",
              std::format("Pronto em {}. Confira que as licenças da arte e dos sons do jogo também vão "
                          "junto, se elas pedirem.",
                          options.pack)
                  .c_str());
  return {};
}

std::optional<std::string> packedGame() {
  std::string folder = programFolder() + inside;
  std::error_code code;
  if (!fs::exists(pathOf(folder) / ".adam" / "name", code)) return std::nullopt;
  return folder;
}

std::string licensesText() { return {std::begin(licenseBytes), std::end(licenseBytes)}; }

}  // namespace adam
