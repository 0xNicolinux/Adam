#pragma once
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "estado/schema.hpp"

namespace adam {

// Um movimento de quem anda, e a que velocidade o pé não escorrega nele.
struct GroundMove {
  std::string clip;
  float speed = 0;
};

// Um movimento que as regras pedem pelo nome, com plays.
struct Deed {
  std::string clip;
  std::string above;   // só deste osso para cima, sem parar as pernas; vazio: o corpo inteiro
  bool loops = false;  // até as regras pararem
};

// Um pedaço do corpo que cai: uma cápsula presa a um osso, e os ossos sem pedaço vão com o de cima.
struct Limb {
  std::string bone;
  std::string tip;  // até onde ela vai: outro osso, ou
  Vec3 reach;       // este tanto a partir do próprio, com o modelo em repouso
  float radius = 0.05F, mass = 1;
  float swing = 0.8F, twist = 0.4F;  // até onde abre e torce a partir do repouso, em radianos
  Vec3 hinge;                        // dobra só em volta deste eixo do modelo, como um joelho,
  float least = 0, most = 0;         // de um ângulo a outro
  float firm = 1;                    // quanto o corpo ainda se segura: 0, um pano
};

// Um arquivo .moves.luau: que movimento o personagem faz em cada situação.
struct Moves {
  std::vector<GroundMove> ground;  // do mais lento, parado, ao mais rápido
  std::string rise, fall, land;    // vazios: continua o do chão
  float blend = 0.15F;             // segundos para passar de um a outro
  float turning = 12;              // a pressa com que se vira para onde anda
  float rising = 1;                // segundos para se levantar de onde caiu; 0: de uma vez
  std::map<std::string, Deed, std::less<>> deeds;
  std::vector<Limb> limbs;  // o primeiro é o do meio do corpo
};

}  // namespace adam
