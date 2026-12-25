#include <cstdio>
#include <exception>
#include <string_view>
#include <vector>

#include "app/headless.hpp"
#include "app/options.hpp"
#include "app/play.hpp"
#include "base/error.hpp"

namespace {

int fail(const adam::Error& error, int code) {
  std::fprintf(stderr, "erro: %s\n", error.text().c_str());
  return code;
}

int run(int argc, char** argv) {
  const std::vector<std::string_view> args(argv + (argc > 0 ? 1 : 0), argv + argc);
  const auto options = adam::parseOptions(args);
  if (!options) return fail(options.error(), 2);
  if (!options->game.empty()) {
    const auto done =
        options->action == adam::Action::window ? adam::runWindow(*options) : adam::runHeadless(*options);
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
