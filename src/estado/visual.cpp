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
      // Os dois abaixo ficam no objeto state.
      {"view",
       {{"eye", Vec3{0, 0, 10}},
        {"toward", Vec3{}},
        {"lens", 40.0},  // abertura vertical em graus; 0 = sem perspectiva, para 2D
        {"span", 10.0},  // sem perspectiva: altura visível, em metros
        {"exposure", 1.0}}},
      {"sky",
       {{"sunFrom", Vec3{0.4F, 1, 0.6F}},  // direção de onde vem o sol
        {"sunLight", Vec3{2, 1.9F, 1.7F}},
        {"skyLight", Vec3{0.25F, 0.3F, 0.4F}},      // luz que vem de cima
        {"groundLight", Vec3{0.12F, 0.1F, 0.08F}},  // e a que volta do chão
        {"backdrop", Vec3{0.2F, 0.3F, 0.45F}}}},    // cor do fundo
  };
}

}  // namespace adam
