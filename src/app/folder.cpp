#include "app/folder.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <expected>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "app/files.hpp"
#include "base/compiled.hpp"
#include "base/error.hpp"
#include "jogo/game.hpp"
#include "jogo/library.hpp"

namespace adam {

Folder::Folder(const std::string& path, bool packed)
    : path_(pathOf(path)),
      packed_(packed),
      library_(std::make_shared<Library>([this](const std::string& name) { return read(name); })) {}

std::optional<Folder::Stamp> Folder::stampOf(const std::string& name) const {
  std::error_code code;
  const auto file = path_ / pathOf(name);
  const Stamp stamp{.time = std::filesystem::last_write_time(file, code),
                    .size = code ? 0 : std::filesystem::file_size(file, code)};
  return code ? std::nullopt : std::optional(stamp);
}

std::string Folder::name() const {
  if (auto given = readFile(path_ / ".adam" / "name", "name")) return *std::move(given);
  std::error_code code;
  std::filesystem::path path = std::filesystem::weakly_canonical(path_, code);
  if (!path.has_filename()) path = path.parent_path();  // terminava em barra
  const std::u8string name = path.filename().u8string();
  return {name.begin(), name.end()};
}

Result<std::string> Folder::read(const std::string& name) {
  // Antes de ler: se mudar durante a leitura, a mudança conta.
  const auto now = stampOf(name);
  {
    const std::scoped_lock lock(mutex_);
    known_[name] = {.read = now, .seen = now};
  }
  auto text = readAsset(path_, name);
  if (text && !packed_ && isCompiled(*text)) {
    return std::unexpected(Error{"está compilado: só o executável que veio com este jogo o abre", name});
  }
  return text;
}

std::vector<std::string> Folder::languages() const {
  std::vector<std::string> out;
  std::error_code code;
  for (const auto& entry : std::filesystem::directory_iterator(path_ / "texts", code)) {
    if (entry.path().extension() == ".luau") out.push_back(entry.path().stem().string());
  }
  std::ranges::sort(out);
  return out;
}

std::vector<std::string> Folder::matching(const std::string& pattern) const {
  std::vector<std::string> out;
  const std::size_t star = pattern.find('*');
  const std::size_t slash = pattern.rfind('/', star);
  if (star == std::string::npos || pattern.contains("..") || pattern.starts_with('/')) return out;
  const std::string folder = slash == std::string::npos ? "" : pattern.substr(0, slash + 1);
  const std::string start = pattern.substr(folder.size(), star - folder.size());
  const std::string end = pattern.substr(star + 1);
  std::error_code code;
  for (const auto& entry : std::filesystem::directory_iterator(path_ / pathOf(folder), code)) {
    const std::string name = entry.path().filename().string();
    if (name.size() >= start.size() + end.size() && name.starts_with(start) && name.ends_with(end))
      out.push_back(folder + name);
  }
  std::ranges::sort(out);
  return out;
}

Result<GameSource> Folder::readSource() {
  auto components = read("components.luau");
  if (!components) return std::unexpected(std::move(components).error());
  auto rules = read("game.luau");
  if (!rules) return std::unexpected(std::move(rules).error());
  GameSource source{.components = *std::move(components),
                    .rules = *std::move(rules),
                    .read = [this](const std::string& name) { return read(name); },
                    .library = library_};
  for (const auto& [name, target] :
       {std::pair{"wave.luau", &source.wave}, std::pair{"controls.luau", &source.controls}}) {
    auto text = read(name);
    if (text) {
      *target = *std::move(text);
    } else if (stampOf(name)) {  // existe, mas não abriu
      return std::unexpected(std::move(text).error());
    }
  }
  return source;
}

std::vector<std::string> Folder::changed() {
  if (next_.empty()) {
    const auto now = std::chrono::steady_clock::now();
    if (now - looked_ < std::chrono::milliseconds(250)) return {};
    looked_ = now;
  }
  std::vector<std::string> out;
  const std::scoped_lock lock(mutex_);
  auto at = known_.lower_bound(next_);
  for (int left = 24; left > 0 && at != known_.end(); --left, ++at) {
    auto& [name, known] = *at;
    const auto stamp = stampOf(name);
    if (stamp != known.read && stamp == known.seen) {
      known.read = stamp;
      out.push_back(name);
    }
    known.seen = stamp;
  }
  next_ = at == known_.end() ? "" : at->first;
  return out;
}

}  // namespace adam
