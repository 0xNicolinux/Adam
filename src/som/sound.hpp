#pragma once
#include <cstddef>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "base/asset.hpp"
#include "base/error.hpp"
#include "estado/world.hpp"

namespace adam {

// O som de uma partida. Só lê o mundo: a partida é a mesma com ou sem ele.
class Sound {
 public:
  // device: toca de verdade; sem ele, as amostras só saem por next(). Um computador sem som não é um erro.
  Sound(ReadAsset read, bool device);
  Sound(Sound&&) noexcept;
  Sound& operator=(Sound&&) = delete;
  ~Sound();

  // Toca um arquivo que não é do jogo, no volume que quem joga escolheu.
  Result<void> lead(const World& world, std::span<const std::byte> file);
  // Acompanha a partida até o passo atual.
  Result<void> follow(const World& world);
  // Deixa prontos os sons curtos que devem ser pedidos. Pode ser chamado em outra thread, e um que não abre
  // não é erro aqui.
  void prepare(const std::vector<std::string>& names);
  // O arquivo mudou no disco. Se o novo não servir, o antigo continua.
  Result<void> renew(const std::string& name);
  // Cala tudo, ou volta de onde estava.
  void pause(bool wanted);
  // As amostras de um passo, dois lados intercalados. Só sem device.
  [[nodiscard]] std::vector<float> next();

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace adam
