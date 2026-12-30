#include "fisica/components.hpp"

#include <string>
#include <vector>

#include "estado/schema.hpp"

namespace adam {

namespace {

// Prende dois corpos. Pinos e eixos ficam no espaço de cada um, e os dois deixam de colidir entre si.
ComponentSpec jointComponent() {
  using Text = std::string;
  return {"joint",
          {{"from", EntityId{}},
           {"to", EntityId{}},
           // ball; hinge gira só no eixo; cone é a articulação de um corpo; weld os une, com a mesma
           // orientação; slide corre no eixo; rope só não deixa afastar mais que slack.
           {"link", Text("ball")},
           {"fromPin", Vec3{}},  // onde se prende em from, visto do meio dele
           {"toPin", Vec3{}},    // e em to
           {"fromAxis", Vec3{0, 1, 0}},
           {"toAxis", Vec3{0, 1, 0}},
           // De que lado o giro é zero, atravessado no eixo: hinge abre swing para cada lado de onde os dois
           // coincidem. Zero: a engine escolhe, e os corpos começam alinhados.
           {"fromSide", Vec3{}},
           {"toSide", Vec3{}},
           {"swing", 3.0},     // abertura máxima do cone, ou do hinge para cada lado
           {"twist", 3.0},     // torção máxima do cone, para cada lado
           {"slack", 1.0},     // comprimento da corda, ou quanto o slide corre para cada lado
           {"bend", Vec3{}},   // pose que o motor busca, como em turn; no hinge, só z; no slide, x em metros
           {"strength", 0.0},  // torque máximo do motor, ou força no slide; 0 desliga
           {"stiffness", 4.0}}};  // pressa com que o motor chega a bend
}

// Boia em pool e no mar de wave: a água empurra cada parte molhada, então ele sobe, vira e desce a
// onda.
// Em quem tem walker, e no que é fixed ou moved, só mede buoyWet; nadar é das regras.
ComponentSpec buoyComponent() {
  return {
      "buoy",
      {{"buoyRest", 0.5},    // quanto do corpo fica dentro d'água, parado; acima de 1, afunda
       {"buoyDrag", 1.0},    // quanto a água o segura e a correnteza o leva
       {"buoyWaves", 1.0},   // força dos anéis que ele faz em pool ao cair, balançar e passar; 0 = nenhum
       {"buoyLeak", 0.0},    // casco furado: quanto dele enche por segundo, todo na água; fora dela, escorre
       {"buoyFull", 0.0},    // quanto já encheu, de 0 a 1; as regras o esvaziam escrevendo 0
       {"buoyWet", 0.0},     // quem escreve é a engine: quanto dele está na água, de 0 a 1
       {"buoyRing", -1.0}},  // e o segundo do último anel que ele fez
      "body"};
}

}  // namespace

std::vector<ComponentSpec> physicsComponents() {
  using Text = std::string;
  return {
      // Metros, quilos, segundos e radianos. Mudar qualquer campo vale no passo seguinte.
      {"body",
       {{"speed", Vec3{}},          // metros por segundo
        {"spin", Vec3{}},           // giro por segundo, em volta deste eixo
        {"kind", Text("dynamic")},  // dynamic; fixed não se move; moved segue só a própria speed
        // box; sphere (size.x); capsule e cylinder (size.x por size.y, de pé); ramp, uma caixa cortada que
        // sobe para +x; hull, o modelo de solid com os vãos preenchidos; mesh, o modelo como ele é, que não
        // cai nem é empurrado.
        {"shape", Text("box")},
        {"size", Vec3{1, 1, 1}},  // medidas de fora a fora; em hull e mesh, multiplica o modelo
        {"solid", Text("")},      // arquivo .glb de hull e mesh
        {"mass", 1.0},            // em quilos
        {"friction", 0.5},        // de 0, gelo, a 1, borracha
        {"bounce", 0.0},          // de 0, não quica, a 1, volta com a mesma força
        {"flat", false},          // 2D: anda em x e y e gira em z
        {"ghost", false},         // percebe toques, mas não empurra
        {"oneWay", false},        // só segura quem vem de cima. As lajes de um mapa, #ledges, já são assim
        {"group", Text("")},      // nome de um grupo, como "enemy"
        {"ignores", Text("")}},   // grupos que ele atravessa sem tocar, separados por espaço
       "place"},
      // Um personagem que anda: sobe degrau e rampa, desliza na parede e vai com a plataforma em que pisa.
      // As regras escrevem speed a cada passo, e a gravidade entra sozinha. Em cima de algo que anda, speed é
      // em relação a ele. Depois do passo, speed diz quanto ele andou de verdade: contra uma parede, zero.
      // turn é das regras, kind e bounce não contam, e at continua sendo o meio do corpo.
      {"walker",
       {{"stepUp", 0.3},       // altura do degrau que ele sobe sem pular, em metros
        {"maxSlope", 50.0},    // inclinação máxima em que para de pé, em graus
        {"pushForce", 100.0},  // força máxima com que empurra corpos, em newtons
        {"fallScale", 1.0},    // quanto da gravidade ele sente
        // Daqui para baixo, quem escreve é a engine.
        {"grounded", false},
        {"groundNormal", Vec3{}},  // para onde o chão olha
        {"ground", EntityId{}},    // em que corpo ele pisa
        {"offGround", 0.0}},       // há quantos segundos está sem chão
       "body"},
      // Uma plataforma, barca ou elevador que vai e volta sozinho entre onde nasceu e ferryTo, com quem
      // estiver
      // em cima. Pede kind = "moved". Quem tem travel espera por ela, embarca e desce do outro lado.
      {"ferry",
       {{"ferryTo", Vec3{}},   // a outra ponta, no meio do corpo
        {"ferrySpeed", 2.0},   // metros por segundo
        {"ferryRest", 2.0},    // quanto fica parada em cada ponta, em segundos
        {"ferryGoing", true},  // falso: para onde está, e ninguém conta com ela
        // Daqui para baixo, quem escreve é a engine.
        {"ferryBack", false},   // está voltando
        {"ferryRested", 0.0},   // há quantos segundos está parada na ponta
        {"ferryHome", Vec3{}},  // a primeira ponta
        {"ferrySet", false}},
       "body"},
      buoyComponent(),
      // Vai sozinho até um lugar, em volta do que não se move, e escreve speed por conta própria. Com walker,
      // anda, salta, se deixa cair e pega ferry; sem ele, voa: em 3D, ou pelo plano 2D com flat.
      {"travel",
       {{"goAfter", EntityId{}},  // atrás de quem; vazio: até goTo
        {"goTo", Vec3{}},         // um lugar no chão
        {"going", true},          // falso: as regras voltam a mandar em speed
        {"goSpeed", 3.0},         // metros por segundo
        {"goNear", 0.3},  // para a esta distância do destino, em metros; de goAfter, contada entre os corpos
        {"goJump", 0.0},  // até que altura salta; 0 = não salta
        {"goDrop", 1.0},  // de que altura aceita se deixar cair
        // Daqui para baixo, quem escreve é a engine.
        {"goDone", false},     // chegou
        {"goBlocked", false},  // não há caminho até lá: vai só até onde dá
        {"goNext", Vec3{}},    // a próxima parada, no chão
        {"goLeap", 0.0},
        {"goFlight", 0.0},
        {"goFerry", EntityId{}},  // a plataforma que espera ou em que está
        {"goAboard", false},
        {"goYield", EntityId{}},  // a quem dá passagem em um lugar estreito
        {"goNook", Vec3{}},       // e onde espera ele passar
        {"goWait", 0.0}},
       "body"},
      jointComponent(),
      // Fica no objeto state.
      {"physics", {{"gravity", Vec3{0, -9.81F, 0}}}},
  };
}

}  // namespace adam
