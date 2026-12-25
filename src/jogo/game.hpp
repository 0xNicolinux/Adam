#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "base/error.hpp"
#include "estado/world.hpp"
#include "script/script.hpp"

namespace adam {

// O texto dos arquivos de um jogo. Quem lê o disco é o app.
struct GameSource {
  std::string components;
  std::string rules;
};

// Uma partida: o mundo e as regras. Um passo é sempre 1/60 de segundo.
class Game {
 public:
  // Começa uma partida nova. A mesma semente dá os mesmos sorteios.
  static Result<Game> start(const GameSource& source, std::uint64_t seed);
  // Continua do ponto em que a foto foi tirada.
  static Result<Game> open(const GameSource& source, std::span<const std::byte> photo);

  // Depois de um erro a partida não pode continuar: o passo ficou pela metade.
  Result<void> step(const Input& input);
  [[nodiscard]] const World& world() const { return *world_; }

 private:
  static Result<Game> create(const GameSource& source, World world);

  std::unique_ptr<World> world_;  // o script guarda o endereço
  std::unique_ptr<Script> script_;
};

}  // namespace adam
