#include "estado/visual.hpp"

#include <string>
#include <vector>

#include "estado/schema.hpp"

namespace adam {

std::vector<ComponentSpec> placeComponents() {
  return {{"place",
           {{"at", Vec3{}}, {"turn", Vec3{}}}}};  // eixo do giro, com o ângulo no comprimento; em 2D, só z
}

std::vector<ComponentSpec> visualComponents() {
  using Text = std::string;
  return {
      // Sprite e malha são a mesma coisa: um sprite é um plano na cena, com a mesma luz e sombra.
      {"look",
       {{"model", Text("sprite")},  // sprite, box, sphere ou ring
        {"image", Text("")},        // PNG na pasta do jogo; vazio é branco
        {"relief", Text("")},       // PNG com a direção da superfície em cada ponto (normal map)
        {"scale", Vec3{1, 1, 1}},   // em metros
        {"tint", Vec3{1, 1, 1}},
        {"glow", 0.0}},  // quanto brilha sozinho
       "place"},
      {"lamp",
       {{"light", Vec3{1, 1, 1}},  // cor
        {"power", 10.0},
        {"reach", 10.0}},  // até onde ilumina, em metros
       "place"},
      // O mar, com uma onda que quebra ao longo de x e anda para +z. O corte dela está em wave.luau.
      {"wave",
       {{"waveAge", 0.0},  // idade da quebra no lugar do objeto: a linha de wave.luau, contada do 0
        {"peel", 0.2},     // quanto a idade cai por metro em +x: a quebra corre para lá
        {"travel", 0.0},   // metros por segundo que as regras a fazem andar; só a espuma usa
        {"aging", 0.0},    // e quanto a idade sobe por segundo; só o borrifo usa
        {"deepWater", Vec3{0.004F, 0.09F, 0.2F}},
        {"shallowWater", Vec3{0.03F, 0.5F, 0.5F}},
        {"seabed", 6.0},    // a que profundidade está o fundo, em volta da onda
        {"clarity", 2.5}},  // metros de água até a cor de shallowWater virar a de deepWater
       "place"},
      // Um ponto do rastro que algo deixou na água. Os do mesmo trail se ligam, do mais novo ao mais velho.
      {"wake",
       {{"trail", 0.0},
        {"mark", Vec3{}},     // x e skin, o quarto valor de waves.at; o z não conta
        {"breadth", 0.3},     // meia largura, em metros, ao nascer; ela cresce com o tempo
        {"froth", 1.0},       // espuma, de 0 a 1; com 0, o rastro se interrompe
        {"wakeTime", 0.0}}},  // segundos desde que foi deixado; quem conta e apaga são as regras
      // Os dois abaixo ficam no objeto state.
      {"view",
       {{"eye", Vec3{0, 0, 10}},
        {"toward", Vec3{}},
        {"lens", 40.0},  // abertura vertical em graus; 0 = sem perspectiva, para 2D
        {"span", 10.0},  // sem perspectiva: altura visível, em metros
        {"exposure", 1.0},
        {"antialias", true}}},  // falso só em pixel art puro, em que cada degrau é de propósito
      {"sky",
       {{"sunFrom", Vec3{0.4F, 1, 0.6F}},  // direção de onde vem o sol
        {"sunLight", Vec3{2, 1.9F, 1.7F}},
        {"skyLight", Vec3{0.25F, 0.3F, 0.4F}},      // luz que vem de cima
        {"groundLight", Vec3{0.12F, 0.1F, 0.08F}},  // e a que volta do chão
        {"backdrop", Vec3{0.2F, 0.3F, 0.45F}},      // cor do fundo
        {"dome", false},                            // céu aberto: backdrop vira a cor do horizonte
        {"zenith", Vec3{0.05F, 0.2F, 0.55F}},       // e esta, a do alto
        {"clouds", 0.4}}},                          // de 0, limpo, a 1, coberto
  };
}

}  // namespace adam
