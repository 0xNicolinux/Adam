#pragma once
#include <cstddef>
#include <vector>

#include "estado/model.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"

namespace adam {

// Os fios de um personagem: cabelo, colar, barra da roupa. Cada ponto tem peso, volta à pose, esbarra no
// corpo e fica à mesma distância dos vizinhos (dinâmica por posições, com oito partes por passo).
class Strands {
 public:
  // O ar em volta, em metros por segundo.
  void blow(Vec3 wind) { wind_ = wind; }

  // Avança um passo de 1/60 s. placed são os ossos no modelo, já com a pose, e saem com os fios no lugar.
  // figure leva o modelo ao mundo: é por ela que o movimento do corpo chega aos fios.
  void step(const ModelFile& model, const Placed& figure, std::vector<Placed>& placed);
  // Esquece o balanço: o próximo passo começa com os fios assentados na pose.
  void settle() { points_.clear(); }

 private:
  struct Point {
    Vec3 at, before;         // no mundo
    Vec3 target, wasTarget;  // onde a pose o quer agora e onde queria no passo anterior
    float light = 1;         // o inverso da massa; 0 = preso
    std::size_t bead = 0;    // o osso
    bool posed = false;      // tem força para voltar à pose
    Quat rest;               // o giro do osso em repouso, no modelo
    Vec3 weight;             // o peso que ele sente neste passo
  };
  struct Solid {
    Vec3 a, b;
    float radius = 0;
  };
  struct Link {
    std::size_t a = 0, b = 0;
    float length = 0;
  };

  void prepare(const ModelFile& model);
  void aim(const ModelFile& model, const Placed& figure, const std::vector<Placed>& placed);
  void part(const ModelFile& model, float share);
  void join(const std::vector<Link>& links);
  void push(const ModelFile& model, float share);
  void apply(const ModelFile& model, const Placed& figure, std::vector<Placed>& placed) const;

  std::vector<Point> points_;               // de todos os fios, um depois do outro
  std::vector<std::size_t> firsts_;         // onde cada fio começa
  std::vector<Link> links_;                 // entre vizinhos de um fio
  std::vector<Link> ties_;                  // e entre fios
  std::vector<Solid> solids_, wereSolids_;  // o corpo no fim e no começo do passo
  Vec3 wind_;
};

}  // namespace adam
