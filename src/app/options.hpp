#pragma once
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "base/error.hpp"
#include "base/image.hpp"

namespace adam {

enum class Action { help, version, window, headless, agent, check, create, pack, licenses };

struct Options {
  Action action = Action::help;
  std::string game;                    // pasta do jogo
  std::string tape;                    // partida gravada
  std::string load;                    // foto de onde continuar
  std::string player;                  // pasta dos dados de quem joga; vazia: a do sistema, ou nenhuma
  std::string save;                    // foto do último passo
  std::string photos;                  // pasta que recebe uma foto por passo
  std::optional<std::uint64_t> steps;  // quadro em que parar; sem ele, o fim da fita
  std::uint64_t seed = 1;
  std::optional<std::uint64_t> threads;  // da física; vazio: metade dos núcleos
  bool hashes = false;
  std::string shot;            // PNG do último quadro
  std::string shots;           // pasta que recebe um PNG por quadro
  std::string show = "tones";  // etapa do desenho que aparece
  Extent size{.width = 1280, .height = 720};
  // O lado da imagem calculada, em % do da mostrada. Vazio: na janela, o que a placa aguentar.
  std::optional<std::uint64_t> scale;
  bool paced = false;        // o mesmo ajuste, pedido sem janela
  std::string sound;         // WAV com o som da partida
  std::uint64_t memory = 0;  // limite dos modelos e imagens na placa, em MB; 0: o que ela permitir
  // Sem janela, a abertura no lugar da partida, até este quadro. Na janela sem tela, pede que ela toque.
  std::optional<std::uint64_t> opening;
  bool silent = false;      // não abre o dispositivo de som
  bool times = false;       // tempo de cada passada na placa
  std::string trace;        // arquivo que recebe quanto cada quadro levou
  std::uint64_t rate = 60;  // quadros por segundo de --trace sem janela, como em uma tela mais rápida
  std::string inspect;      // objeto em que o inspetor abre; vazio: ele começa fechado
  std::string pack;         // pasta que recebe o jogo pronto para entregar
  std::string name;         // o nome dele; vazio: o da pasta
  std::string with;         // o executável que vai junto; vazio: este
  std::string program;      // o caminho deste executável
  bool packed = false;      // é o executável de um jogo entregue: sem inspetor, sem olhar os arquivos
  bool rays = true;         // usa os raios da placa, se ela os tem
  bool validate = false;    // validação do Vulkan
  bool raw = false;         // PNG sem filtro nem compressão, para um script ler depressa
};

[[nodiscard]] unsigned threadsFor(const Options& options);

// Lê os argumentos da linha de comando, sem o nome do programa.
[[nodiscard]] Result<Options> parseOptions(std::span<const std::string_view> args);

[[nodiscard]] std::string_view helpText();

}  // namespace adam
