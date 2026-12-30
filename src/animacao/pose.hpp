#pragma once
#include <cstddef>
#include <optional>
#include <span>
#include <vector>

#include "estado/model.hpp"
#include "estado/space.hpp"

namespace adam {

// Um dos movimentos que se misturam em uma pose.
struct Layer {
  const Clip* clip = nullptr;
  double moment = 0;  // em que segundo dele
  float weight = 1;
  bool loops = false;
  // Só deste osso para cima, por cima dos outros movimentos: weight vai de 0, nada, a 1, só ele.
  std::optional<std::size_t> above = {};
};

// Onde está cada osso, em relação ao pai, em um instante de um movimento.
[[nodiscard]] std::vector<Placed> sampleClip(const Clip& clip, double moment, bool loops);
// Dos lugares em relação ao pai para os lugares no modelo.
[[nodiscard]] std::vector<Placed> inModel(const ModelFile& model, std::span<const Placed> local);

// Dobra um membro de dois ossos para a ponta chegar a goal, com o joelho ou o cotovelo no mesmo plano.
// Muda só local. Se falta um dos dois ossos acima de tip, não faz nada.
void reachFor(const ModelFile& model, std::vector<Placed>& local, std::size_t tip, const Placed& goal);

// Gira o membro em volta da linha que vai do ombro à mão, ou do quadril ao pé, para a dobra não ficar abaixo
// de low. As pontas não se mexem. O giro da ponta continua.
void liftBend(const ModelFile& model, std::vector<Placed>& local, std::size_t tip, float low);

// Leva a ponta de um membro a um lugar do modelo.
struct Reach {
  std::size_t tip = 0;
  Vec3 goal;
  float grip = 1;  // de 0, a pose, a 1, o lugar
};

// O que as regras pedem do corpo, por cima dos movimentos. Os lugares são do modelo.
struct Posture {
  Quat lean;  // deita o corpo por cima dos pés, que não saem do lugar
  Vec3 gaze;
  float heed = 0;  // quanto a cabeça obedece a gaze, de 0 a 1
  // Quanto as pernas andam para um lado diferente do que o peito olha, em radianos.
  float slant = 0;
  std::vector<Reach> reaches;
};

// A média dos movimentos, no modelo. Os pesos não precisam somar 1. Sem nenhum, é o repouso.
// Os membros que pisam ficam onde os movimentos os puseram. Falta placeHelpers.
[[nodiscard]] std::vector<Placed> blendLayers(const ModelFile& model, std::span<const Layer> layers,
                                              const Posture& posture = {});
// Os mesmos lugares, em relação ao pai.
[[nodiscard]] std::vector<Placed> inParent(const ModelFile& model, std::span<const Placed> placed);

// Um pé e o chão que há embaixo dele.
struct Sole {
  std::size_t tip = 0;
  float lift = 0;  // a que altura o chão está, em relação ao plano em que o modelo pisa
  Quat tilt;       // para onde ele se inclina
};
// Desce o corpo sink e leva cada pé ao chão dele, dobrando os joelhos.
[[nodiscard]] std::vector<Placed> settleFeet(const ModelFile& model, std::span<const Placed> placed,
                                             float sink, std::span<const Sole> soles);

// Uma folga para a cabeça: ninguém vira mais que isto além da pose, em radianos.
constexpr float widestGaze = 1.1F;
// Põe os ossos auxiliares entre os que eles acompanham, e leva junto os fios presos neles.
void placeHelpers(const ModelFile& model, std::vector<Placed>& placed);

// O que move cada vértice do repouso até a pose.
[[nodiscard]] std::vector<Rows> bonesOf(const ModelFile& model, std::span<const Placed> placed);

}  // namespace adam
