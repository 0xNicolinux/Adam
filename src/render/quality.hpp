#pragma once
#include <cstdint>
#include <string_view>

#include "base/error.hpp"
#include "estado/world.hpp"
#include "render/scene.hpp"

namespace adam {

// As predefinições gráficas, da mais leve à mais pesada. A alta é a imagem de referência, a das capturas.
enum class Preset : std::uint8_t { minimum, low, medium, high, ultra };

// Quanto trabalho cada parte da imagem dá à placa.
struct Quality {
  float scale = 1;               // lado da imagem calculada em relação ao da mostrada
  std::uint32_t shadowSide = 0;  // da imagem com as sombras do sol, em pontos
  bool contact = true;           // a sombra curta, de encostar
  float cloudSteps = 0;          // quantas amostras das nuvens cada ponto soma
  bool rays = true;              // os reflexos seguem os raios da placa
  bool occlusion = true, bounce = true;
  bool motion = true, bloom = true, grain = true, shafts = true;
  bool operator==(const Quality&) const = default;
};
[[nodiscard]] Quality qualityOf(Preset level);

// O que quem joga escolheu, nos campos do componente options.
struct Wanted {
  bool automatic = true;  // a engine escolhe o nível e a escala
  Quality quality;
};
// automatic: o nível a que a engine chegou nesta placa.
[[nodiscard]] Result<Wanted> readQuality(const World& world, Preset automatic);

// Tira da cena o que a qualidade dispensa.
void ease(const Quality& quality, Scene& scene);

}  // namespace adam
