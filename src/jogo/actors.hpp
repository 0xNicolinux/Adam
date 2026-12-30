#pragma once
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "animacao/pose.hpp"
#include "base/error.hpp"
#include "estado/model.hpp"
#include "estado/moves.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"
#include "estado/world.hpp"
#include "jogo/library.hpp"

namespace adam {

// Quem tem actor: a velocidade do corpo, o chão e plays decidem que movimentos aparecem e quanto de cada um.
// Escreve só os campos dele, depois da física.
[[nodiscard]] Result<void> stepActors(World& world, Library& library);

// Um movimento que aparece agora.
struct Showing {
  std::string clip;
  double moment = 0;  // em que segundo dele
  float weight = 1;
  bool loops = false;
  std::string above = {};  // só deste osso para cima; vazio: o corpo inteiro
};

// O que um ator mostra neste passo, dos movimentos do chão aos que ele faz por cima.
[[nodiscard]] std::vector<Showing> showingOf(const World& world, EntityId id, const Moves& moves,
                                             const ModelFile& model);
// O modelo em relação ao objeto: virado para onde ele olha, com os pés embaixo do corpo.
[[nodiscard]] Placed standing(const World& world, EntityId id);

// Onde o modelo de um objeto está, com a base do ator. O tamanho entra depois: os ossos trabalham na medida
// do arquivo.
struct Whereabouts {
  Placed placed;
  float size = 1;

  [[nodiscard]] Vec3 inside(Vec3 at) const { return (inverse(placed.turn) * (at - placed.at)) * (1 / size); }
};
[[nodiscard]] Whereabouts whereIs(const World& world, EntityId id);

// Os mesmos movimentos, achados no modelo e prontos para misturar.
[[nodiscard]] Result<std::vector<Layer>> layersOf(const ModelFile& model,
                                                  const std::vector<Showing>& showing);
[[nodiscard]] Result<std::size_t> jointIn(const ModelFile& model, const std::string& name);
[[nodiscard]] Error unknownClip(const std::string& name);

// Quantos segundos dura um movimento do modelo, de osso ou de sprite. Nada se ele não existe.
[[nodiscard]] std::optional<double> lengthOf(const ModelFile& model, std::string_view clip);

}  // namespace adam
