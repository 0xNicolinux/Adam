#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "base/error.hpp"
#include "estado/world.hpp"
#include "fisica/physics.hpp"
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
  // Começa uma partida nova. A mesma semente dá os mesmos sorteios. O número de threads da física
  // não muda o resultado.
  static Result<Game> start(const GameSource& source, std::uint64_t seed, unsigned threads = 1);
  // Continua do ponto em que a foto foi tirada.
  static Result<Game> open(const GameSource& source, std::span<const std::byte> photo, unsigned threads = 1);

  // Depois de um erro a partida não pode continuar: o passo ficou pela metade.
  Result<void> step(const Input& input);
  [[nodiscard]] const World& world() const { return *world_; }
  [[nodiscard]] std::vector<std::byte> photo() const { return world_->photo(physics_->memory()); }

 private:
  static Result<Game> create(const GameSource& source, World world, unsigned threads);

  std::unique_ptr<World> world_;  // o script e a física guardam o endereço
  std::unique_ptr<Physics> physics_;
  std::unique_ptr<Script> script_;
};

}  // namespace adam
