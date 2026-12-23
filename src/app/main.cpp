#include "player.hpp"
#include <SDL3/SDL_main.h>
#include <cstdlib>
#include <iostream>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

static const char *usage = R"(uso: adam <pasta do jogo> [opções]

Sem a pasta, usa a pasta `jogo` ao lado do executável, se existir.
Sem opções abre a janela: Esc sai, F5 recarrega, F6 salva, F9 volta ao save,
F11 tela cheia, F12 captura.

  --agent            comandos JSONL pela entrada padrão, sem janela
  --headless         joga sem janela e imprime o estado final
  --frames N         até o quadro N (sem fita, o padrão é 600)
  --replay fita      usa as entradas de uma fita {"steps":N,"input":{...}}
  --record fita      grava as entradas
  --trace arquivo    grava entrada e estado de cada quadro
  --digest arquivo   grava um resumo de cada campo do estado, por quadro
  --load / --save    save para começar / para guardar no fim
  --shot imagem      captura o último quadro (.png ou .bmp)
  --scale N          capturas N vezes maiores (1 a 8)
  --live             desenha cada quadro como na janela, com a história do antisserrilhado
  --wav arquivo      grava o som da partida sem janela
  --persist arquivo  onde guardar s.persist
  --times arquivo    na janela, grava quanto cada quadro demorou, em ms (.csv)
)";

// Um jogo distribuído traz a pasta `jogo` ao lado do executável e abre com dois cliques.
static std::string besideExecutable() {
  const char *base = SDL_GetBasePath();
  const auto folder = adam::pathOf(base ? base : "") / "jogo";
  std::error_code none;
  return base && adam::fs::exists(folder / "scene.json", none) ? adam::textOf(folder) : "";
}

// Aberto com dois cliques: ninguém lê a saída de erros, então o aviso precisa de uma janela. Num
// terminal, ou com outro programa lendo por um cano ou arquivo, a janela só travaria quem espera.
static bool nobodyReads() {
#ifdef _WIN32
  const DWORD kind = GetFileType(GetStdHandle(STD_ERROR_HANDLE));
  if (kind == FILE_TYPE_PIPE || kind == FILE_TYPE_DISK)
    return false;
  DWORD one = 0; // um console só nosso fecha junto com o programa
  return !GetConsoleWindow() || GetConsoleProcessList(&one, 1) == 1;
#else
  struct stat to {};
  return !isatty(STDERR_FILENO) && !(fstat(STDERR_FILENO, &to) == 0 && (S_ISFIFO(to.st_mode) || S_ISREG(to.st_mode)));
#endif
}

static adam::Options parse(int argc, char **argv) {
  adam::Options o;
  for (int n = 1; n < argc; ++n) {
    const std::string arg = argv[n];
    auto value = [&]() -> std::string {
      adam::check(n + 1 < argc, "falta o valor de " + arg);
      return argv[++n];
    };
    auto number = [&](int low, int high) {
      const auto text = value();
      adam::check(!text.empty() && text.size() < 9 &&
                      text.find_first_not_of("0123456789") == std::string::npos,
                  arg + " precisa ser um inteiro");
      const int v = std::stoi(text);
      adam::check(v >= low && v <= high, arg + " vai de " + std::to_string(low) + " a " +
                                             std::to_string(high));
      return v;
    };
    if (arg == "--help" || arg == "-h") {
      std::cout << usage;
      std::exit(0);
    } else if (arg == "--agent")
      o.agent = true;
    else if (arg == "--headless")
      o.headless = true;
    else if (arg == "--frames")
      o.frames = number(0, 10000000);
    else if (arg == "--live")
      o.live = true;
    else if (arg == "--scale")
      o.scale = number(1, 8);
    else if (arg == "--replay")
      o.replay = value();
    else if (arg == "--record")
      o.record = value();
    else if (arg == "--trace")
      o.trace = value();
    else if (arg == "--digest")
      o.digest = value();
    else if (arg == "--load")
      o.load = value();
    else if (arg == "--save")
      o.save = value();
    else if (arg == "--shot")
      o.shot = value();
    else if (arg == "--wav")
      o.wav = value();
    else if (arg == "--persist")
      o.persist = value();
    else if (arg == "--times")
      o.times = value();
    else if (arg.starts_with("-"))
      adam::fail("opção desconhecida: " + arg + " (veja --help)");
    else {
      adam::check(o.folder.empty(), "informe só uma pasta de jogo");
      o.folder = arg;
    }
  }
  if (o.folder.empty())
    o.folder = besideExecutable(), o.released = true;
  adam::check(!o.folder.empty() || !nobodyReads(),
              "Não achei a pasta \"jogo\" ao lado deste programa.\n\nSe você abriu de dentro do .zip, "
              "feche-o, clique nele com o botão direito, escolha Extrair Tudo e abra o programa na "
              "pasta extraída.");
  adam::check(!o.folder.empty(), "informe a pasta do jogo (veja --help)");
  adam::check(o.wav.empty() || o.agent || o.headless,
              "--wav só funciona com --headless ou --agent");
  return o;
}

int main(int argc, char **argv) try {
  const auto options = parse(argc, argv);
  adam::Player player(options);
  if (options.agent)
    return player.serve(std::cin, std::cout) ? 1 : 0;
  player.run();
  return 0;
} catch (const std::exception &e) {
  std::cerr << "erro: " << e.what() << '\n';
  if (argc == 1 && nobodyReads())
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Não foi possível abrir o jogo", e.what(), nullptr);
  return 1;
}
