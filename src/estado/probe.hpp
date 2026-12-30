#pragma once
#include <optional>
#include <string>
#include <vector>

#include "base/error.hpp"
#include "estado/schema.hpp"
#include "estado/world.hpp"

namespace adam {

// Um corpo achado no caminho de uma busca.
struct Finding {
  EntityId entity;
  Vec3 at, normal;  // onde foi tocado, e para fora dele
  float distance = 0;
};

// Que corpos contam em uma busca.
struct Choice {
  EntityId skip;       // este não
  std::string groups;  // só os destes grupos, separados por espaço; vazio: todos
  bool ghosts = false;
};

// Um raio de from a to. Com radius, é uma bola que anda por ele.
struct Path {
  Vec3 from, to;
  float radius = 0;
  Choice choice;
};

// Uma bola, ou uma caixa se size tiver medida.
struct Zone {
  Vec3 at;
  float radius = 0;
  Vec3 size, turn;
  Choice choice;
};

// Uma plataforma que vai e volta. As pontas são o meio do alto dela em cada uma.
struct Crossing {
  EntityId ferry;
  Vec3 from, to, size;
  float speed = 1, rest = 0;  // metros por segundo, e os segundos parada em cada ponta
};

// De onde a onde alguém quer ir, e o corpo dele. Os pontos podem estar a qualquer altura acima do chão.
struct Errand {
  Vec3 from, to;
  float radius = 0.35F, height = 1.8F;
  float stepUp = 0.3F, slope = 50;  // o degrau que ele sobe, em metros, e a rampa, em graus
  float jump = 0, drop = 0;         // até que altura pula e de que altura aceita cair
  float pace = 3;                   // a velocidade, que diz até onde um pulo chega
  float gravity = 9.81F;
  bool flat = false;    // 2D: anda em x e y, na profundidade de from
  bool floats = false;  // não pisa em nada: contorna por qualquer lado, também por cima
  std::string ignores;  // grupos que ele atravessa
  std::vector<Crossing> ferries;
  EntityId aboard;  // em qual delas ele já está
};
struct Stop {
  Vec3 at;             // no chão
  float leap = 0;      // com que velocidade para cima ele salta para chegar aqui; 0 = andando
  bool falls = false;  // ou deixando-se cair
  EntityId ferry;      // ou levado por esta plataforma
};
struct Route {
  std::vector<Stop> stops;  // sem o ponto de partida
  bool whole = false;       // falso: não há caminho, e este só chega o mais perto que dá
};

// As perguntas que as regras fazem à física. Quem responde é o módulo fisica. As respostas são da cena como
// ela ficou no fim do passo anterior; na abertura da partida, como está.
class Probe {
 public:
  virtual ~Probe() = default;
  Probe() = default;
  Probe(const Probe&) = delete;
  Probe& operator=(const Probe&) = delete;

  // O primeiro corpo no caminho.
  virtual Result<std::optional<Finding>> first(const Path& path) = 0;
  // Todos, do mais perto ao mais longe, cada um uma vez.
  virtual Result<std::vector<Finding>> along(const Path& path) = 0;
  // Os que tocam a região, em ordem de objeto.
  virtual Result<std::vector<EntityId>> inside(const Zone& zone) = 0;
  // O caminho em volta do que não se move (kind = "fixed").
  virtual Result<Route> way(const Errand& errand) = 0;
};

}  // namespace adam
