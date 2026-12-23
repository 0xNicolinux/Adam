#include "game.hpp"
#include <cstdlib>
#include <iostream>
#include <set>

namespace adam {
namespace {
constexpr int instructionsPerStep = 2'000'000;

void validate(const J &s) {
  check(s.is_object(), "o estado precisa ser uma tabela com nomes");
  check(s.contains("frame") && s["frame"].is_number_integer() && s["frame"] >= 0,
        "s.frame precisa ser um inteiro a partir de 0");
  if (const auto list = s.find("entities"); list != s.end() && !list->empty()) {
    check(list->is_array(), "s.entities precisa ser uma lista");
    std::set<std::string> ids;
    size_t n = 0;
    for (const auto &e : *list) {
      const auto where = "s.entities[" + std::to_string(++n) + "]";
      check(e.is_object() && e.contains("id") && e["id"].is_string() &&
                !e["id"].get_ref<const std::string &>().empty(),
            where + " precisa de um id em texto");
      const auto &id = e["id"].get_ref<const std::string &>();
      check(ids.insert(id).second, where + ": id repetido: " + id);
      for (const char *key : {"x", "y", "w", "h"})
        check(!e.contains(key) || e[key].is_number(),
              where + " (" + id + "): " + key + " precisa ser um número");
    }
  }
  if (const auto sounds = s.find("sounds"); sounds != s.end() && !sounds->empty()) {
    check(sounds->is_array(), "s.sounds precisa ser uma lista; use adam.play e adam.tone");
    for (const auto &sound : *sounds)
      check(sound.is_object(), "cada item de s.sounds é uma tabela");
  }
}
} // namespace

Game::Game(fs::path where) : folder(std::move(where)) {
  const auto file = folder / "scene.json";
  s = readJson(file);
  check(s.is_object(), textOf(file) + " precisa ser um objeto JSON");
  if (!s.contains("frame"))
    s["frame"] = 0;
  name = textOf(fs::absolute(folder).lexically_normal().filename());
  for (const char *key : {"title", "project"})
    if (s.contains(key)) {
      check(s[key].is_string(), std::string("scene.json: ") + key + " precisa ser texto");
      name = s[key];
    }
  validate(s);
  reload();
}
void Game::reload() {
  Script next(folder, instructionsPerStep);
  next.run("game.lua");
  rules.reset();
  rules.emplace(std::move(next));
}
void Game::step(const J &input) {
  J before = s;
  before.erase("sounds"); // os sons valem por um passo
  rules->call("step", {&before, &input}, 1);
  lua_State *l = *rules;
  const bool table = lua_istable(l, -1);
  J next = table ? read(l) : J();
  lua_pop(l, 1);
  check(table, "step(s, input) precisa devolver o estado: faltou `return s`?");
  next["frame"] = frame() + 1;
  validate(next);
  s = std::move(next);
  writeProgress();
}
void Game::save(const fs::path &path) const {
  writeFile(path, dump({{"schema", 1}, {"project", name}, {"state", s}}) + "\n");
}
void Game::load(const fs::path &path) {
  auto root = readJson(path);
  check(root.is_object() && root.value("schema", J()) == 1 &&
            root.value("project", J()) == name && root.contains("state"),
        textOf(path) + " não é um save deste jogo (" + name + ")");
  validate(root["state"]);
  s = std::move(root["state"]);
}
fs::path Game::progressPath() const {
  std::string slug;
  for (unsigned char c : name)
    slug += (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                    c == '-'
                ? char(c)
                : '_';
  fs::path root;
#ifdef _WIN32
  if (const wchar_t *data = _wgetenv(L"APPDATA"))
    root = data;
#else
  if (const char *data = std::getenv("XDG_DATA_HOME"); data && *data)
    root = data;
  else if (const char *home = std::getenv("HOME"))
    root = fs::path(home) / ".local/share";
#endif
  return root.empty() ? root : root / "adam/saves" / (slug + ".json");
}
void Game::keepProgress(const fs::path &path) {
  progress = path;
  if (!path.empty() && fs::exists(path)) {
    try {
      const auto saved = readJson(path);
      check(saved.is_object(), "não é um objeto");
      for (const auto &[key, value] : saved.items())
        s["persist"][key] = value;
    } catch (const std::exception &e) {
      std::cerr << "progresso ignorado: " << e.what() << '\n';
      auto aside = path;
      aside += ".corrompido";
      std::error_code ignored;
      fs::rename(path, aside, ignored);
    }
  }
  written = s.value("persist", J());
}
// Falha de disco avisa, mas não derruba a partida.
void Game::writeProgress() {
  if (progress.empty())
    return;
  auto now = s.value("persist", J());
  if (now == written)
    return;
  written = std::move(now);
  try {
    if (progress.has_parent_path())
      fs::create_directories(progress.parent_path());
    writeFile(progress, dump(written) + "\n");
  } catch (const std::exception &e) {
    std::cerr << "progresso não gravado: " << e.what() << '\n';
  }
}
} // namespace adam
