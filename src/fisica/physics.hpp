#pragma once
#include <cstddef>
#include <memory>
#include <span>
#include <vector>

#include "base/error.hpp"
#include "estado/world.hpp"

namespace adam {

// O mundo físico de uma partida. Ele persiste entre os passos, e as colunas de body e joint são o
// que o jogo vê dele: o que o script mudar ali é levado para cá, e o resultado volta para lá.
class Physics {
 public:
  // O resultado não depende do número de threads.
  Physics(World& world, unsigned threads);
  ~Physics();
  Physics(const Physics&) = delete;
  Physics& operator=(const Physics&) = delete;

  // Leva para o mundo físico o que mudou nas colunas.
  Result<void> sync();
  // sync, 1/60 de segundo de simulação, e o resultado nas colunas.
  Result<void> step();

  // O que o mundo físico lembra e as colunas não mostram: contatos, sono, forças das juntas.
  [[nodiscard]] std::vector<std::byte> memory() const;
  // Com as colunas já no lugar, refaz o mundo físico e devolve a memória a ele.
  Result<void> restore(std::span<const std::byte> memory);

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace adam
