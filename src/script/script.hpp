#pragma once
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <variant>

#include "base/asset.hpp"
#include "base/error.hpp"
#include "estado/family.hpp"
#include "estado/probe.hpp"
#include "estado/wave.hpp"
#include "estado/world.hpp"

namespace adam {

// O que o jogador faz em um passo: "right" = true, "aim" = 0.5, e "name" = "Bia" de um campo de texto.
using Input = std::map<std::string, std::variant<bool, double, std::string>, std::less<>>;

// Tudo o que as regras alcançam. Precisa durar mais que elas e não pode mudar de endereço.
struct Surroundings {
  World& world;
  Probe& probe;
  Stage& stage;
  Carver& carver;
  const WaveShape* wave;  // vazio se o jogo não tem onda
  ReadAsset read;         // lê os outros arquivos das regras, que o script pede com require
};

// As regras de um jogo. O arquivo devolve { start = function() ... end, step = function(input) ... end }.
// Elas mexem direto no mundo; nada do que o script guarda por conta própria entra no save.
class Script {
 public:
  static Result<std::unique_ptr<Script>> open(Surroundings around, const std::string& file,
                                              std::string_view source);
  virtual ~Script() = default;
  Script(const Script&) = delete;
  Script& operator=(const Script&) = delete;

  virtual Result<void> start() = 0;
  virtual Result<void> step(const Input& input) = 0;

 protected:
  Script() = default;
};

}  // namespace adam
