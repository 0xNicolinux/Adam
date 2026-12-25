#include "app/options.hpp"

#include <charconv>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <system_error>

#include "base/error.hpp"

namespace adam {
namespace {

struct TextOption {
  std::string_view name;
  std::string Options::* target;
};
constexpr TextOption textOptions[] = {{"--tape", &Options::tape},
                                      {"--load", &Options::load},
                                      {"--save", &Options::save},
                                      {"--photos", &Options::photos}};

Result<std::uint64_t> parseNumber(std::string_view name, std::string_view text) {
  std::uint64_t value = 0;
  const auto [end, code] = std::from_chars(text.data(), text.data() + text.size(), value);
  if (code != std::errc{} || end != text.data() + text.size()) {
    return std::unexpected(Error{std::format("{} pede um número inteiro; recebeu {}", name, text)});
  }
  return value;
}

// Opção que leva um valor. Falso se o nome não for de nenhuma.
Result<bool> parseValued(Options& options, std::string_view name, std::string_view value) {
  for (const TextOption& option : textOptions) {
    if (option.name != name) continue;
    options.*option.target = value;
    return true;
  }
  if (name != "--steps" && name != "--seed" && name != "--threads") return false;
  const auto number = parseNumber(name, value);
  if (!number) return std::unexpected(number.error());
  if (name == "--steps") {
    options.steps = *number;
  } else if (name == "--seed") {
    options.seed = *number;
  } else if (*number >= 1 && *number <= 64) {
    options.threads = *number;
  } else {
    return std::unexpected(Error{"--threads vai de 1 a 64"});
  }
  return true;
}

}  // namespace

Result<Options> parseOptions(std::span<const std::string_view> args) {
  Options options;
  for (std::size_t i = 0; i < args.size(); ++i) {
    const std::string_view arg = args[i];
    if (arg == "--help" || arg == "--version") {
      options.action = arg == "--help" ? Action::help : Action::version;
      return options;
    }
    if (arg == "--headless") {
      options.action = Action::headless;
    } else if (arg == "--hashes") {
      options.hashes = true;
    } else if (!arg.starts_with("--")) {
      if (!options.game.empty()) return std::unexpected(Error{std::format("argumento a mais: {}", arg)});
      options.game = arg;
    } else {
      const bool last = i + 1 == args.size();
      const auto known = parseValued(options, arg, last ? "1" : args[i + 1]);
      if (!known) return std::unexpected(known.error());
      if (!*known)
        return std::unexpected(Error{std::format("opção desconhecida: {}. Veja adam --help", arg)});
      if (last) return std::unexpected(Error{std::format("falta o valor de {}", arg)});
      ++i;
    }
  }
  if (!options.game.empty() && options.action != Action::headless) {
    return std::unexpected(Error{"a janela ainda não existe nesta versão. Use --headless"});
  }
  if (options.game.empty() && !args.empty()) return std::unexpected(Error{"falta a pasta do jogo"});
  return options;
}

std::string_view helpText() {
  return "adam " ADAM_VERSION
         " (em construção: roda as regras, ainda não desenha)\n"
         "\n"
         "adam PASTA --headless [opções]\n"
         "  --tape FITA     joga a partida gravada, um JSON por linha\n"
         "  --steps N       para no quadro N; sem isso, no fim da fita\n"
         "  --seed N        semente dos sorteios de uma partida nova (padrão: 1)\n"
         "  --threads N     threads da física; não muda o resultado (padrão: 1)\n"
         "  --load FOTO     continua da foto, no mesmo ponto da fita\n"
         "  --save FOTO     grava a foto do último quadro\n"
         "  --photos PASTA  grava uma foto por quadro\n"
         "  --hashes        mostra o quadro e o resumo do estado, um por linha\n"
         "adam --version    mostra a versão\n";
}

}  // namespace adam
