#include "app/options.hpp"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>

#include "base/error.hpp"

namespace adam {
namespace {

struct TextOption {
  std::string_view name;
  std::string Options::* target;
};
constexpr TextOption textOptions[] = {
    {"--tape", &Options::tape},     {"--load", &Options::load},       {"--save", &Options::save},
    {"--player", &Options::player}, {"--sound", &Options::sound},     {"--photos", &Options::photos},
    {"--shot", &Options::shot},     {"--pack", &Options::pack},       {"--name", &Options::name},
    {"--with", &Options::with},     {"--inspect", &Options::inspect}, {"--trace", &Options::trace},
    {"--shots", &Options::shots}};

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
    if (value != "tones" && value != "surfaces" && value != "shadows" && value != "occlusion" &&
        value != "bounce" && value != "mirrors" && value != "shapes") {
      return std::unexpected(
          Error{"--show aceita tones, shapes, surfaces, occlusion, bounce, mirrors ou shadows"});
    }
    options.show = value;
    return true;
  }
  if (name == "--scale" && value == "auto") {
    options.paced = true;
    return true;
  }
  if (name != "--steps" && name != "--seed" && name != "--threads" && name != "--scale" &&
      name != "--memory" && name != "--rate" && name != "--opening")
    return false;
  const auto number = parseNumber(name, value);
  if (!number) return std::unexpected(number.error());
  if (name == "--steps") {
    options.steps = *number;
  } else if (name == "--seed") {
    options.seed = *number;
  } else if (name == "--scale") {
    if (*number < 50 || *number > 100) return std::unexpected(Error{"--scale vai de 50 a 100, ou é auto"});
    options.scale = *number;
  } else if (name == "--rate") {
    if (*number < 60 || *number > 480 || *number % 60 != 0)
      return std::unexpected(Error{"--rate é um múltiplo de 60, até 480"});
    options.rate = *number;
  } else if (name == "--opening") {
    options.opening = *number;
  } else if (name == "--memory") {
    options.memory = *number;
  } else if (*number >= 1 && *number <= 64) {
    options.threads = *number;
  } else {
    return std::unexpected(Error{"--threads vai de 1 a 64"});
  }
  return true;
}

}  // namespace

unsigned threadsFor(const Options& options) {
  if (options.threads) return static_cast<unsigned>(*options.threads);
  return std::clamp(std::thread::hardware_concurrency() / 2, 1U, 8U);
}

Result<Options> parseOptions(std::span<const std::string_view> args) {
  Options options;
  for (std::size_t i = 0; i < args.size(); ++i) {
    const std::string_view arg = args[i];
    if (arg == "--help" || arg == "--version") {
      options.action = arg == "--help" ? Action::help : Action::version;
      return options;
    }
    if (arg == "--licenses") {
      options.action = Action::licenses;
      return options;
    }
    if (arg == "--headless") {
      options.action = Action::headless;
    } else if (arg == "--agent") {
      options.action = Action::agent;
    } else if (arg == "--check") {
      options.action = Action::check;
    } else if (arg == "--new") {
      options.action = Action::create;
    } else if (arg == "--hashes") {
      options.hashes = true;
    } else if (arg == "--silent") {
      options.silent = true;
    } else if (arg == "--times") {
      options.times = true;
    } else if (arg == "--no-rays") {
      options.rays = false;
    } else if (arg == "--raw") {
      options.raw = true;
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
  if (!options.pack.empty()) options.action = Action::pack;
  if (options.game.empty() && !args.empty()) return std::unexpected(Error{"falta a pasta do jogo"});
  if (!options.game.empty() && options.action == Action::help) options.action = Action::window;
  return options;
}

std::string_view helpText() {
  return "adam " ADAM_VERSION
         "\n\n"
         "adam PASTA [opções]             abre o jogo em uma janela\n"
         "adam PASTA --headless [opções]  roda sem janela\n"
         "adam PASTA --check [opções]     confere: joga as fitas de tapes/, olha os expect delas, repete a\n"
         "                                segunda metade de cada uma e abre as cenas; --shots grava imagens\n"
         "adam PASTA --agent [opções]     joga por texto, um pedido JSON por linha na entrada:\n"
         "                                "
         "{\"steps\":60,\"input\":{\"steer\":1},\"until\":{\"state.score\":{\">=\":3}},\n"
         "                                 "
         "\"get\":[\"hero.at\"],\"list\":\"body\",\"shot\":\"a.png\",\"save\":\"a.foto\"}\n"
         "adam --new PASTA                cria um projeto vazio que já roda\n"
         "adam PASTA --pack DESTINO       monta uma pasta pronta para entregar, com o executável\n"
         "  --name NOME     nome do jogo e do executável (padrão: o da pasta)\n"
         "  --with ADAM     usa outro executável da Adam, como o do Windows (padrão: este)\n"
         "  --tape FITA     joga a partida gravada, um JSON por linha\n"
         "  --steps N       para no quadro N; sem isso, no fim da fita ou ao fechar\n"
         "  --seed N        semente dos sorteios de uma partida nova (padrão: 1)\n"
         "  --threads N     threads da física; não muda o resultado (padrão: metade dos núcleos)\n"
         "  --load FOTO     continua da foto, no mesmo ponto da fita\n"
         "  --save FOTO     grava a foto do último quadro\n"
         "  --player PASTA  onde ficam recordes e opções; sem janela ou com fita, só usa se for pedida\n"
         "  --photos PASTA  só sem janela: grava uma foto por quadro\n"
         "  --shot PNG      grava a imagem do último quadro\n"
         "  --shots PASTA   sem janela: grava a imagem de cada quadro\n"
         "  --sound WAV     só sem janela: grava o som da partida\n"
         "  --opening N     só sem janela: em vez da partida, a abertura da Adam até o quadro N, para\n"
         "                  --shot, --shots e --sound\n"
         "  --silent        abre a janela sem som\n"
         "  --size LxA      tamanho da janela ou da imagem (padrão: 1280x720)\n"
         "  --scale N       calcula a imagem com N% do lado e a amplia; mais leve. auto: o que a\n"
         "                  placa aguentar a 60 quadros por segundo, que é o padrão da janela sem fita\n"
         "  --memory MB     quanto os modelos e as imagens podem ocupar na placa (padrão: 60% dela)\n"
         "  --show ETAPA    mostra tones (final), shapes (tudo em cinza), surfaces (luz),\n"
         "                  occlusion (cantos e frestas), bounce (luz rebatida),\n"
         "                  mirrors (reflexos) ou shadows\n"
         "  --inspect NOME  abre com o inspetor (F1) neste objeto: state, #12 ou o called de uma peça\n"
         "  --no-rays       reflete como em uma placa sem raios: o que está fora da tela, por blocos\n"
         "  --raw           grava as imagens sem comprimir: maiores, e um script as lê muito mais rápido\n"
         "  --validate      confere cada uso do Vulkan; um aviso vira erro\n"
         "  --hashes        só sem janela: mostra o quadro e o resumo do estado, um por linha\n"
         "  --times         só sem janela: mostra quanto cada passada ocupou a placa, em média\n"
         "  --trace ARQUIVO grava um JSON por quadro com quanto levou cada parte dele, para achar trancos;\n"
         "                  sem janela, joga e desenha no ritmo de 60 quadros por segundo\n"
         "  --rate N        com --trace e sem janela: desenha N quadros por segundo, como em uma tela de N "
         "Hz\n"
         "adam --version    mostra a versão\n"
         "adam --licenses   mostra as licenças do que está dentro do executável\n";
}

}  // namespace adam
