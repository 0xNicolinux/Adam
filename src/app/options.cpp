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
constexpr TextOption textOptions[] = {{"--tape", &Options::tape}, {"--load", &Options::load},
                                      {"--save", &Options::save}, {"--photos", &Options::photos},
                                      {"--shot", &Options::shot}, {"--shots", &Options::shots}};

constexpr std::uint64_t maxSide = 8192;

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
  if (name == "--size") {
    const auto cross = value.find('x');
    const auto width = parseNumber(name, value.substr(0, cross));
    const auto height = parseNumber(name, cross == std::string_view::npos ? "" : value.substr(cross + 1));
    if (!width || !height || *width < 16 || *height < 16 || *width > maxSide || *height > maxSide) {
      return std::unexpected(Error{"--size pede largura e altura, como 1280x720"});
    }
    options.size = {.width = static_cast<std::uint32_t>(*width),
                    .height = static_cast<std::uint32_t>(*height)};
    return true;
  }
  if (name == "--show") {
    if (value != "tones" && value != "surfaces" && value != "shadows" && value != "shapes") {
      return std::unexpected(Error{"--show aceita tones, shapes, surfaces ou shadows"});
    }
    options.show = value;
    return true;
  }
  if (name != "--steps" && name != "--seed" && name != "--threads" && name != "--scale") return false;
  const auto number = parseNumber(name, value);
  if (!number) return std::unexpected(number.error());
  if (name == "--steps") {
    options.steps = *number;
  } else if (name == "--seed") {
    options.seed = *number;
  } else if (name == "--scale") {
    if (*number < 50 || *number > 100) return std::unexpected(Error{"--scale vai de 50 a 100"});
    options.scale = *number;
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
    } else if (arg == "--validate") {
      options.validate = true;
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
  if (options.game.empty() && !args.empty()) return std::unexpected(Error{"falta a pasta do jogo"});
  if (!options.game.empty() && options.action == Action::help) options.action = Action::window;
  return options;
}

std::string_view helpText() {
  return "adam " ADAM_VERSION
         "\n\n"
         "adam PASTA [opções]             abre o jogo em uma janela\n"
         "adam PASTA --headless [opções]  roda sem janela\n"
         "  --tape FITA     joga a partida gravada, um JSON por linha\n"
         "  --steps N       para no quadro N; sem isso, no fim da fita ou ao fechar\n"
         "  --seed N        semente dos sorteios de uma partida nova (padrão: 1)\n"
         "  --threads N     threads da física; não muda o resultado (padrão: 1)\n"
         "  --load FOTO     continua da foto, no mesmo ponto da fita\n"
         "  --save FOTO     grava a foto do último quadro\n"
         "  --photos PASTA  só sem janela: grava uma foto por quadro\n"
         "  --shot PNG      grava a imagem do último quadro\n"
         "  --shots PASTA   só sem janela: grava a imagem de cada quadro\n"
         "  --size LxA      tamanho da janela ou da imagem (padrão: 1280x720)\n"
         "  --scale N       calcula a imagem com N% do lado e a amplia; mais leve (padrão: 100)\n"
         "  --show ETAPA    mostra tones (final), shapes (tudo em cinza), surfaces (luz) ou shadows\n"
         "  --validate      confere cada uso do Vulkan; um aviso vira erro\n"
         "  --hashes        só sem janela: mostra o quadro e o resumo do estado, um por linha\n"
         "adam --version    mostra a versão\n";
}

}  // namespace adam
