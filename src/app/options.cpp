#include "app/options.hpp"

#include <expected>
#include <format>
#include <span>
#include <string_view>

#include "base/error.hpp"

namespace adam {

Result<Action> parseOptions(std::span<const std::string_view> args) {
  if (args.empty()) return Action::help;
  if (args.size() > 1) {
    return std::unexpected(Error{std::format("argumento a mais: {}. Veja adam --help", args[1])});
  }
  if (args[0] == "--help") return Action::help;
  if (args[0] == "--version") return Action::version;
  return std::unexpected(Error{std::format("opção desconhecida: {}. Veja adam --help", args[0])});
}

std::string_view helpText() {
  return "adam " ADAM_VERSION
         " (em construção: ainda não abre jogos)\n"
         "  --help      mostra esta ajuda\n"
         "  --version   mostra a versão\n";
}

}  // namespace adam
