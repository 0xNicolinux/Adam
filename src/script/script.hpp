#pragma once
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <variant>

#include "base/error.hpp"
#include "estado/wave.hpp"
#include "estado/world.hpp"

namespace adam {

// O que o jogador faz em um passo: "right" = true, "aim" = 0.5.
using Input = std::map<std::string, std::variant<bool, double>, std::less<>>;

// As regras de um jogo. O arquivo devolve { start = function() ... end, step = function(input) ... end }.
// Elas mexem direto no mundo; nada do que o script guarda por conta própria entra no save.
class Script {
 public:
  // O mundo e a onda, se houver, precisam durar mais que o script e não podem mudar de endereço.
  static Result<std::unique_ptr<Script>> open(World& world, const WaveShape* wave, const std::string& file,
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
