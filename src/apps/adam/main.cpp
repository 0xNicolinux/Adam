// Executável adam: partidas 2D com janela, sem janela ou pelo agente.
#include "player.hpp"
#include "runtime/cli.hpp"
#include <stdexcept>
#include <SDL3/SDL_main.h>
#include <iostream>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/spdlog.h>

static adam::Options parseOptions(int argc, char **argv) {
  adam::Options o;
  adam::Args args(argc, argv);
  for (std::string arg; args.next(arg);) {
    if (arg == "--game")
      o.dir = args.value();
    else if (arg == "--play")
      o.play = true;
    else if (arg == "--restricted")
      o.restricted = true;
    else if (arg == "--headless")
      o.head = true;
    else if (arg == "--agent")
      o.head = o.agent = true;
    else if (arg == "--auto")
      o.bot = true;
    else if (arg == "--frames")
      o.limit = std::stoi(args.value());
    else if (arg == "--record")
      o.record = args.value();
    else if (arg == "--replay")
      o.replay = args.value();
    else if (arg == "--trace")
      o.trace = args.value();
    else if (arg == "--load")
      o.load = args.value();
    else if (arg == "--save")
      o.save = args.value();
    else if (arg == "--persist")
      o.persist = args.value();
    else if (arg == "--shot")
      o.shot = args.value();
    else
      throw std::runtime_error("opção desconhecida: " + arg);
  }
  adam::check(!o.dir.empty(), "informe o projeto com --game <pasta>");
  return o;
}

int main(int argc, char **argv) try {
  spdlog::set_default_logger(spdlog::stderr_color_mt("Adam"));
  auto options = parseOptions(argc, argv);
  adam::Player player(options);
  if (options.agent)
    adam::serveSession(std::cin, std::cout, player);
  else
    player.run();
  return 0;
} catch (const std::exception &e) {
  spdlog::error("{}", e.what());
  return 1;
}
