#pragma once
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "base/error.hpp"
#include "base/image.hpp"

namespace adam {

enum class Action { help, version, window, headless };

struct Options {
  Action action = Action::help;
  std::string game;                    // pasta do jogo
  std::string tape;                    // partida gravada
  std::string load;                    // foto de onde continuar
  std::string save;                    // foto do último passo
  std::string photos;                  // pasta que recebe uma foto por passo
  std::optional<std::uint64_t> steps;  // quadro em que parar; sem ele, o fim da fita
  std::uint64_t seed = 1;
  std::uint64_t threads = 1;  // da física
  bool hashes = false;
  std::string shot;            // PNG do último quadro
  std::string shots;           // pasta que recebe um PNG por quadro
  std::string show = "tones";  // etapa do desenho que aparece
  Extent size{.width = 1280, .height = 720};
  std::uint64_t scale = 100;  // lado da imagem calculada, em % do da mostrada
  bool validate = false;      // validação do Vulkan
};

// Lê os argumentos da linha de comando, sem o nome do programa.
[[nodiscard]] Result<Options> parseOptions(std::span<const std::string_view> args);

[[nodiscard]] std::string_view helpText();

}  // namespace adam
