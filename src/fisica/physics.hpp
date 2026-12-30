#pragma once
#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "base/error.hpp"
#include "estado/model.hpp"
#include "estado/probe.hpp"
#include "estado/schema.hpp"
#include "estado/wave.hpp"
#include "estado/world.hpp"

namespace adam {

// O mundo físico de uma partida. Ele persiste entre os passos, e as colunas de body e joint são o
// que o jogo vê dele: o que o script mudar ali é levado para cá, e o resultado volta para lá.
class Physics final : public Probe {
 public:
  // O resultado não depende do número de threads. solids acha os modelos de hull e mesh.
  // wave é o corte da onda, ou nullptr, e vive mais que ela.
  Physics(World& world, unsigned threads, FindSolid solids, const WaveShape* wave = nullptr);
  ~Physics() override;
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

  // Monta adiantada a forma de um arquivo, com shape = "mesh" ou "hull". Qualquer thread pode chamar.
  void prepare(const std::string& solid, bool hull);
  // Um arquivo de modelo mudou no disco: os corpos feitos dele são refeitos no próximo passo.
  void renew(const std::string& file);

  Result<std::optional<Finding>> first(const Path& path) override;
  Result<std::vector<Finding>> along(const Path& path) override;
  Result<std::vector<EntityId>> inside(const Zone& zone) override;
  Result<Route> way(const Errand& errand) override;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace adam
