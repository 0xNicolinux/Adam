#include "game.hpp"
#include "lua.hpp"
#ifdef ADAM_BOX2D
#include "physics/box2d.hpp"
#endif
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <unordered_set>

namespace adam {
static constexpr int instructionLimit = 2000000;

Game::Game(const std::string &dir, bool restricted) : vm(newLua()) {
  auto *l = vm.get();
  s = parseFile(dir + "/scene.json");
  check(s.isObject(), dir + "/scene.json precisa ser um objeto JSON");
  const auto name = s.get("project", s.get("title", dir));
  check(name.isString(), "scene.json: title/project precisa ser texto");
  project = name.asString();
  if (restricted) {
    openSandbox(l);
    // O replay depende só do estado: use adam.random(s).
    lua_getglobal(l, "math");
    for (auto name : {"random", "randomseed"}) {
      lua_pushnil(l);
      lua_setfield(l, -2, name);
    }
    lua_pop(l, 1);
  } else {
    luaL_openlibs(l);
  }
  // Vale também fora do modo restrito: laço sem fim não pode travar a janela.
  limitInstructions(
      l,
      [](lua_State *L, lua_Debug *) {
        luaL_error(L, "instruction limit: laço sem fim ou passo pesado demais");
      },
      instructionLimit);
  loadApi(l);
  runFile(l, dir + "/game.lua", "Lua load error");
  validate();
}
void Game::moveEntity(unsigned index, int dx, int dy) {
  check(index < s["entities"].size(), "invalid edit index");
  auto &e = s["entities"][index];
  e["x"] = e["x"].asDouble() + dx;
  e["y"] = e["y"].asDouble() + dy;
}
void Game::validate() const {
  const auto dimension = s.get("dimension", 2);
  check(dimension.isInt() && (dimension.asInt() == 2 || dimension.asInt() == 3),
        "invalid scene dimension: use 2 ou 3");
  check(!s.isMember("frame") || s["frame"].isInt(),
        "s.frame precisa ser inteiro");
  check(s["entities"].isArray() && s["entities"].size(),
        "missing entities: s.entities precisa ser uma lista não vazia");
  std::unordered_set<std::string> ids;
  unsigned n = 0;
  for (auto &e : s["entities"]) {
    const auto where = "entities[" + std::to_string(++n) + "]";
    check(e.isObject(), where + " precisa ser um objeto");
    check(e["id"].isString(), "id must be text: " + where);
    auto id = e["id"].asString();
    check(!id.empty() && ids.insert(id).second,
          "missing or duplicate id: " + (id.empty() ? where : id));
    if (dimension.asInt() == 3) {
      const auto &pos = e["position"];
      check(pos.isArray() && pos.size() == 3 && pos[0].isNumeric() &&
                pos[1].isNumeric() && pos[2].isNumeric() &&
                (s["renderer"] == "lua" || e["model"].isString()),
            "invalid 3D entity: " + id + " precisa de position={x,y,z}");
      continue;
    }
    for (auto k : {"x", "y", "w", "h"})
      check(e[k].isNumeric(),
            "invalid geometry: " + id + " precisa do número " + k);
    check(e["w"].asDouble() > 0 && e["h"].asDouble() > 0,
          "invalid size: " + id);
  }
  check(!s.isMember("sound") || s["sound"].isNumeric(),
        "s.sound é uma frequência em Hz; para arquivos use s.sounds");
  if (!s.isMember("sounds") || s["sounds"].empty())
    return;
  check(s["sounds"].isArray(), "s.sounds precisa ser uma lista");
  double seconds = 0;
  for (const auto &sound : s["sounds"]) {
    check(sound.isObject(), "cada item de s.sounds é {key=...}");
    if (sound["stop"].isBool() && sound["stop"].asBool())
      continue;
    if (sound.isMember("wave")) {
      auto w = sound["wave"].asString();
      auto duration = sound.get("duration", .25).asDouble();
      auto hz = sound.get("frequency", 440).asDouble();
      seconds += duration;
      check(duration >= .001 && duration <= 10 && seconds <= 20 && hz >= 1 &&
                hz <= 20000 && sound.get("attack", .005).asDouble() >= 0 &&
                sound.get("release", .02).asDouble() >= 0,
            "invalid synth parameters");
      check(w == "sine" || w == "square" || w == "triangle" || w == "saw" ||
                w == "noise",
            "unknown synth wave");
      continue;
    }
    check(sound["key"].isString() && s["wav"].isObject() &&
              s["wav"].isMember(sound["key"].asString()),
          "s.sounds: key " + dump(sound["key"]) +
              " não está declarada em scene.json \"wav\"");
  }
}
void Game::restore(J state) {
  check(state["frame"].isUInt(), "invalid snapshot frame");
  s.swap(state);
  try {
    validate();
  } catch (...) {
    s.swap(state);
    throw;
  }
}
void Game::save(const std::string &path) const {
  J header;
  header["schema"] = 1;
  header["project"] = project;
  header["state"] = s;
  std::ofstream out(path + ".tmp");
  out << dump(header) << '\n';
  out.close();
  check(out.good(), "cannot save snapshot");
  std::filesystem::rename(path + ".tmp", path);
}
void Game::load(const std::string &path) {
  auto root = parseFile(path);
  check(root.isObject() && root["schema"].asInt() == 1 &&
            root["project"].asString() == project,
        "incompatible snapshot");
  restore(root["state"]);
}
std::string Game::persistPath() const {
  std::string slug;
  for (unsigned char c : project)
    slug += std::isalnum(c) || c == '-' ? char(c) : '_';
  const char *data = std::getenv("XDG_DATA_HOME");
  std::filesystem::path root;
  if (data && *data)
    root = data;
  else if (const char *home = std::getenv("HOME"))
    root = std::filesystem::path(home) / ".local/share";
  else if (const char *app = std::getenv("APPDATA"))
    root = app;
  else
    return {};
  return (root / "adam/saves" / (slug + ".json")).string();
}
void Game::keepProgress(const std::string &path) {
  progress = path;
  if (!path.empty() && std::filesystem::exists(path)) {
    try {
      auto saved = parseFile(path);
      check(saved.isObject(), "não é um objeto");
      for (const auto &key : saved.getMemberNames())
        s["persist"][key] = saved[key];
    } catch (const std::exception &e) {
      std::cerr << "progresso ignorado (" << path << "): " << e.what() << '\n';
      std::error_code ignored;
      std::filesystem::rename(path, path + ".corrompido", ignored);
    }
  }
  written = s["persist"];
}
// Falha de disco avisa, mas não derruba a partida.
void Game::writeProgress() {
  if (progress.empty() || s["persist"] == written)
    return;
  written = s["persist"];
  std::error_code error;
  const std::filesystem::path path(progress);
  if (path.has_parent_path())
    std::filesystem::create_directories(path.parent_path(), error);
  std::ofstream out(progress + ".tmp");
  out << dump(written) << '\n';
  out.close();
  if (out.good())
    std::filesystem::rename(progress + ".tmp", path, error);
  if (!out.good() || error)
    std::cerr << "não foi possível gravar o progresso em " << progress << '\n';
}
void Game::tick(const J &i) {
  auto *l = vm.get();
  s["sound"] = 0;
  s.removeMember("sounds");
  int f = s["frame"].asInt();
  if (lua_gethook(l))
    limitInstructions(l, lua_gethook(l), instructionLimit);
  lua_getglobal(l, "step");
  check(lua_isfunction(l, -1),
        "game.lua precisa definir function step(s, input)");
  push(l, s);
  push(l, i);
  call(l, 2, 1, "Lua step error");
  check(lua_istable(l, -1),
        "step(s, input) precisa devolver o estado: faltou `return s`?");
  s = read(l);
  lua_pop(l, 1);
  s["frame"] = f + 1;
  validate();
  writeProgress();
  for (const auto &entity : s["entities"]) {
    if (!entity.isMember("physics"))
      continue;
    check(s.get("dimension", 2).asInt() == 2, "physics requires 2D");
#ifdef ADAM_BOX2D
    stepBoxes(s["entities"]);
    break;
#else
    throw std::runtime_error("enable ADAM_BOX2D to use physics");
#endif
  }
}
} // namespace adam
