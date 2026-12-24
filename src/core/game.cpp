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
// Guarda a versão anterior ao lado: uma queda de luz no meio nunca leva as duas.
void writeSafe(const fs::path &path, const J &value) {
  if (path.has_parent_path())
    fs::create_directories(path.parent_path());
  auto before = path;
  before += ".bak";
  std::error_code ignored;
  if (fs::exists(path, ignored))
    fs::rename(path, before, ignored);
  writeFile(path, dump(value) + "\n");
}
J readSafe(const fs::path &path) {
  auto before = path;
  before += ".bak";
  for (const auto &file : {path, before}) {
    std::error_code ignored;
    if (!fs::exists(file, ignored))
      continue;
    try {
      auto value = readJson(file);
      check(value.is_object(), "não é um objeto");
      return value;
    } catch (const std::exception &e) {
      std::cerr << "arquivo ignorado: " << e.what() << '\n';
      auto aside = file;
      aside += ".corrompido";
      fs::rename(file, aside, ignored);
    }
  }
  return {};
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
  before.erase("sounds"); // os sons e a vibração valem por um passo
  before.erase("rumble");
  rules->call("step", {&before, &input}, 1);
  lua_State *l = *rules;
  const bool table = lua_istable(l, -1);
  J next = table ? read(l) : J();
  lua_pop(l, 1);
  check(table, "step(s, input) precisa devolver o estado: faltou `return s`?");
  next["frame"] = frame() + 1;
  validate(next);
  s = std::move(next);
  if (const auto it = s.find("slot"); it != s.end()) {
    const J wanted = std::move(*it);
    s.erase("slot");
    useSlot(wanted);
  }
  writeProgress();
}
// {"save": vaga, "info": o que o menu mostra} ou {"load": vaga}. persist fica fora da vaga.
void Game::useSlot(const J &wanted) {
  check(wanted.is_object(), "s.slot é da engine; use adam.save e adam.load");
  const bool saving = wanted.contains("save");
  const auto id = wanted.value(saving ? "save" : "load", J());
  check(id.is_string() && !id.empty() && id.get_ref<const std::string &>().size() <= 20 &&
            id.get_ref<const std::string &>().find_first_not_of(
                "abcdefghijklmnopqrstuvwxyz0123456789-") == std::string::npos,
        "adam.save: a vaga é um número ou um nome curto, com letras minúsculas");
  fs::path file;
  if (!progress.empty()) {
    file = progress;
    file.replace_extension();
    file += "-" + id.get<std::string>() + ".json";
  }
  if (saving) {
    J kept = s;
    for (const char *key : {"persist", "sounds", "rumble"})
      kept.erase(key);
    s["persist"]["slots"][id.get<std::string>()] = wanted.value("info", J::object());
    slots[id] = std::move(kept);
    if (!file.empty())
      try {
        writeSafe(file, {{"schema", 1}, {"project", name}, {"state", slots[id]}});
      } catch (const std::exception &e) {
        std::cerr << "save não gravado: " << e.what() << '\n';
      }
    return;
  }
  if (!slots.contains(id) && !file.empty())
    if (const auto root = readSafe(file); root.is_object() && root.value("project", J()) == name)
      slots[id] = root.value("state", J());
  if (!slots.contains(id)) {
    std::cerr << "a vaga " << dump(id) << " está vazia\n";
    if (const auto list = s.find("persist"); list != s.end() && list->contains("slots"))
      (*list)["slots"].erase(id.get<std::string>());
    return;
  }
  J next = slots[id];
  next["persist"] = s.value("persist", J::object());
  if (s.contains("keys"))
    next["keys"] = s["keys"]; // o botão que escolheu a vaga não vale de novo
  validate(next);
  s = std::move(next);
}
void Game::save(const fs::path &path) const {
  J root{{"schema", 1}, {"project", name}, {"state", s}};
  if (!slots.empty())
    root["slots"] = slots;
  writeFile(path, dump(root) + "\n");
}
void Game::load(const fs::path &path) {
  auto root = readJson(path);
  check(root.is_object() && root.value("schema", J()) == 1 &&
            root.value("project", J()) == name && root.contains("state"),
        textOf(path) + " não é um save deste jogo (" + name + ")");
  validate(root["state"]);
  s = std::move(root["state"]);
  slots.clear();
  const J kept = root.value("slots", J::object());
  for (const auto &[id, state] : kept.items())
    slots[id] = state;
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
  if (!path.empty())
    if (const auto saved = readSafe(path); saved.is_object())
      for (const auto &[key, value] : saved.items())
        s["persist"][key] = value;
  written = s.value("persist", J());
}
void Game::prefer(const std::string &key, const J &value) {
  if (s.value("persist", J()).is_object())
    s["persist"]["settings"][key] = value;
}
// Falha de disco avisa e tenta de novo dali a pouco, mas não derruba a partida.
void Game::writeProgress() {
  if (progress.empty())
    return;
  auto now = s.value("persist", J());
  if (now == written)
    return;
  if (retry > frame())
    return;
  try {
    writeSafe(progress, now);
    written = std::move(now);
    retry = 0;
  } catch (const std::exception &e) {
    retry = frame() + 300;
    std::cerr << "progresso não gravado: " << e.what() << '\n';
  }
}
} // namespace adam
