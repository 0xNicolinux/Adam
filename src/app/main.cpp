#include <cstdio>
#include <exception>
#include <filesystem>
#include <string_view>
#include <vector>

#include "app/agent.hpp"
#include "app/check.hpp"
#include "app/create.hpp"
#include "app/headless.hpp"
#include "app/options.hpp"
#include "app/pack.hpp"
#include "app/play.hpp"
#include "base/error.hpp"
#include "plataforma/program.hpp"
#include "plataforma/window.hpp"

namespace {

int fail(const adam::Error& error, int code) {
  std::fprintf(stderr, "erro: %s\n", error.text().c_str());
  return code;
}

adam::Result<void> play(const adam::Options& options) {
  switch (options.action) {
    case adam::Action::window:
      return adam::runWindow(options);
    case adam::Action::agent:
      return adam::runAgent(options);
    case adam::Action::check:
      return adam::runCheck(options);
    case adam::Action::pack:
      return adam::packGame(options);
    case adam::Action::create:
      return adam::createGame(options.game);
    default:
      return adam::runHeadless(options);
  }
}

int run(int argc, char** argv) {
  std::vector<std::string_view> args(argv + (argc > 0 ? 1 : 0), argv + argc);
  const auto packed = adam::packedGame();
  if (packed) args.insert(args.begin(), *packed);
  auto options = adam::parseOptions(args);
  if (!options) return fail(options.error(), 2);
  options->packed = packed.has_value();
  if (argc > 0) options->program = adam::programFolder() + std::filesystem::path(argv[0]).filename().string();
  if (options->action == adam::Action::licenses) {
    std::fputs(adam::licensesText().c_str(), stdout);
    return 0;
  }
  if (!options->game.empty()) {
    const auto done = play(*options);
    // Quem abriu um jogo por um ícone não vê o terminal.
    if (!done && packed && options->action == adam::Action::window)
      adam::Window::complain(done.error().text());
    return done ? 0 : fail(done.error(), 1);
  }
  const std::string_view text = options->action == adam::Action::version
                                    ? std::string_view("adam " ADAM_VERSION "\n")
                                    : adam::helpText();
  std::fwrite(text.data(), 1, text.size(), stdout);
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  try {
    return run(argc, argv);
  } catch (const std::exception& e) {
    std::fprintf(stderr, "erro interno: %s\n", e.what());
    return 1;
  }
}
