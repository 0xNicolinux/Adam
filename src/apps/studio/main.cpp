// Executável studio: editor de cenas GLB e partidas 3D (--play).
#include "editor/controls.hpp"
#include "editor/json_vec.hpp"
#include "player.hpp"
#include "runtime/agent.hpp"
#include "runtime/cli.hpp"
#include <SDL3/SDL_main.h>
#include <iostream>

using namespace adam;

namespace {
struct Options {
  std::string path, play, shot, persist;
  bool ui = true, agent = false, validate = false;
};

Options parseOptions(int argc, char **argv) {
  Options o;
  Args args(argc, argv);
  for (std::string arg; args.next(arg);) {
    if (arg == "--agent")
      o.agent = true;
    else if (arg == "--play" && args.hasValue())
      o.play = args.value();
    else if (arg == "--clean")
      o.ui = false;
    else if (arg == "--validate")
      o.validate = true;
    else if (arg == "--persist" && args.hasValue())
      o.persist = args.value();
    else if (arg == "--shot" && args.hasValue())
      o.shot = args.value();
    else
      o.path = arg;
  }
  if (!o.play.empty()) {
    o.path = (std::filesystem::path(o.play) / "scene.json").string();
    o.ui = false;
  }
  check(!o.path.empty(), "uso: studio <scene.json> | --play <projeto> | "
                         "--model <arquivo.glb>");
  return o;
}

void describeModel(const char *path) {
  models::Model m(path);
  J info;
  info["triangles"] = int(m.triangles);
  info["min"] = editor::array3(m.low);
  info["max"] = editor::array3(m.high);
  std::cout << dump(info) << std::endl;
}

void edit(studio::Stage &stage, const Options &o) {
  auto &doc = *stage.document;
  if (o.agent) {
    serveCommands(std::cin, std::cout, [&](const J &cmd) {
      doc.edit(cmd);
      if (cmd.isMember("save"))
        doc.save(cmd["save"].asString());
      if (cmd.isMember("shot"))
        stage.capture(cmd["shot"].asString());
      return doc.inspect();
    });
    return;
  }
  if (!o.shot.empty()) {
    stage.capture(o.shot);
  } else if (!o.validate) {
    stage.draw(false); // cria a janela
    editor::interact(doc, *stage.display, o.path, stage.ui,
                     [&] { stage.draw(false); });
  }
  std::cout << dump(doc.inspect()) << std::endl;
}
} // namespace

int main(int argc, char **argv) try {
  if (argc == 3 && std::string(argv[1]) == "--model") {
    describeModel(argv[2]);
    return 0;
  }
  auto o = parseOptions(argc, argv);
  studio::Stage stage;
  stage.ui = o.ui;
  if (!o.play.empty()) {
    stage.game = std::make_unique<Game>(o.play, true);
    const bool window = !o.agent && o.shot.empty() && !o.validate;
    if (!o.persist.empty())
      stage.game->keepProgress(o.persist);
    else if (window)
      stage.game->keepProgress(stage.game->persistPath());
    if (stage.game->state()["renderer"] == "lua")
      stage.canvas = std::make_unique<three::Canvas3D>(o.play);
  }
  if (!stage.canvas)
    stage.document = std::make_unique<editor::SceneDocument>(o.path);
  if (!o.play.empty())
    studio::play(stage, o.play, o.agent, o.shot, o.validate);
  else
    edit(stage, o);
  return 0;
} catch (const std::exception &e) {
  std::cerr << e.what() << std::endl;
  return 1;
}
