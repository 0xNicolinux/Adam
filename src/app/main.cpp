#include <cstdio>
#include <exception>
#include <string_view>
#include <vector>

#include "app/options.hpp"

namespace {

int run(int argc, char** argv) {
  const std::vector<std::string_view> args(argv + (argc > 0 ? 1 : 0), argv + argc);
  const auto action = adam::parseOptions(args);
  if (!action) {
    std::fprintf(stderr, "erro: %s\n", action.error().text().c_str());
    return 2;
  }
  const std::string_view text =
      *action == adam::Action::version ? std::string_view("adam " ADAM_VERSION "\n") : adam::helpText();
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
