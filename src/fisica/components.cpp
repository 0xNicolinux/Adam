#include "fisica/components.hpp"

#include <string>
#include <vector>

#include "estado/schema.hpp"

namespace adam {

std::vector<ComponentSpec> physicsComponents() {
  using Text = std::string;
  return {
      // Metros, quilos, segundos e radianos. Mudar qualquer campo vale no passo seguinte.
      {"body",
       {{"at", Vec3{}},
        {"turn", Vec3{}},  // eixo do giro, com o ângulo no comprimento; em 2D, só z
        {"speed", Vec3{}},
        {"spin", Vec3{}},
        {"kind", Text("dynamic")},  // dynamic; fixed não se move; moved segue só a própria speed
        {"shape", Text("box")},     // box, sphere (size.x) ou capsule (size.x por size.y, de pé)
        {"size", Vec3{1, 1, 1}},    // medidas de fora a fora
        {"mass", 1.0},
        {"friction", 0.5},
        {"bounce", 0.0},
        {"flat", false},     // 2D: anda em x e y e gira em z
        {"ghost", false}}},  // percebe toques, mas não empurra
      // Prende dois corpos. Pinos e eixos ficam no espaço de cada um, e os dois deixam de colidir entre si.
      {"joint",
       {{"from", EntityId{}},
        {"to", EntityId{}},
        {"link", Text("ball")},  // ball; hinge gira só no eixo; cone é a articulação de um corpo
        {"fromPin", Vec3{}},
        {"toPin", Vec3{}},
        {"fromAxis", Vec3{0, 1, 0}},
        {"toAxis", Vec3{0, 1, 0}},
        {"swing", 3.0},     // abertura máxima do cone, ou do hinge para cada lado
        {"twist", 3.0},     // torção máxima do cone, para cada lado
        {"bend", Vec3{}},   // pose que o motor busca, como em turn; no hinge, só z
        {"strength", 0.0},  // torque máximo do motor; 0 desliga
        {"stiffness", 4.0}}},
      // Fica no objeto state.
      {"physics", {{"gravity", Vec3{0, -9.81F, 0}}}},
  };
}

}  // namespace adam
