#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "base/error.hpp"
#include "estado/model.hpp"
#include "estado/schema.hpp"
#include "estado/spark.hpp"
#include "estado/swell.hpp"
#include "estado/world.hpp"
#include "render/frame_data.hpp"
#include "render/matrix.hpp"

namespace adam {

struct Look {
  EntityId id;
  Vec3 at, scale, tint;
  std::array<Row, 3> rows{};                            // do modelo para o mundo
  float glow = 0, opacity = 1, gloss = -1, metal = -1;  // -1 = o do modelo
  bool softEdge = false, coarse = false, shadow = true, stains = true;
  std::string model, image, relief, finish, shader, shaderImage;
  Vec3 dials = {}, dialTint = {};        // os números do shader do jogo
  std::optional<std::size_t> part = {};  // só este pedaço do modelo aparece
  std::vector<Rows> bones;               // onde estão neste passo, se o modelo segue ossos
};

struct Lamp {
  EntityId id;
  Vec3 at, light;
  float reach = 0;
};

struct View {
  Vec3 eye, toward;
  float tilt = 0, lens = 0, span = 0, exposure = 1;
  bool antialias = true;
  std::uint32_t pixelRows = 0;  // 0 = sem pixel art
  Vec3 stride = {};             // quanto a câmera anda por passo; zero em um corte
};

// O shader do jogo por cima da imagem pronta. Sem nome, não há.
struct ScreenLook {
  std::string shader;
  Vec3 dials, tint;
};

// O desfoque de lente.
struct Lens {
  float focus = 0, blur = 0;
  float motion = 0;  // quanto do quadro o obturador fica aberto
};

// Quem solta partículas. image, seed, phase, newest e last de data só são preenchidos ao desenhar.
struct Emitter {
  EntityId id;
  EmitterData data;
  double from = 0, until = 0;
  std::string image;
  std::span<const SparkFlight> flights = {};  // de quem acompanha as que batem; vale até o fim do desenho
};

// O acabamento da imagem. Os campos são os do componente grade.
struct Grade {
  float bloom = 0, adaptation = 0, contrast = 1, saturation = 1, warmth = 0, vignette = 0, grain = 0;
  Vec3 shadows{1, 1, 1}, lights{1, 1, 1};
};

// Como as coisas tapam a luz umas das outras de perto.
struct Shade {
  float occlusion = 0, occlusionReach = 0, contact = 0, bounce = 0;
};

// A neblina da cena inteira e um pedaço dela. Os campos são os dos componentes mist e fog.
struct Mist {
  float sight = 0, top = 0, fade = 1, forward = 0, patches = 0, patchSize = 1;
  Vec3 color, wind;
};
struct Fog {
  EntityId id;
  Vec3 at, right, up, forward, size, color;
  float sight = 1, edge = 1;
};

// Água parada. Os campos são os do componente pool; half guarda a fundura inteira em y.
struct Pool {
  EntityId id;
  Vec3 at, right, up, forward, half, color, wind, flow;
  float clear = 1, waves = 0, waveSize = 1, foam = 0;
};
struct Ripple {
  Vec3 at;
  double from = 0;
  float height = 0;
};

// Uma marca nas superfícies. Os campos são os do componente decal; half é meia medida para cada lado.
struct Decal {
  EntityId id;
  Vec3 at, right, up, forward, half, tint;
  float show = 1, gloss = -1, metal = -1, layer = 0;
  std::string image, relief;
};

// Uma onda do mar. Os campos são os do componente wave.
struct Sea {
  EntityId id;
  Vec3 at;
  float turn = 0;  // em volta do eixo y
  float age = 0, peel = 0, travel = 0, aging = 0, clarity = 1, seabed = 1, size = 1, ragged = 0;
  Vec3 deep, shallow;
};

// Um ponto do rastro na água. Os campos são os do componente wake.
struct WakePoint {
  EntityId id;
  float trail = 0, x = 0, skin = 0, breadth = 0, strength = 0, time = 0;
};

// O que boia e afunda a água embaixo dele. Os campos são os do componente hull.
struct Hull {
  EntityId id;
  Vec3 at, along, up;  // para onde vão o comprimento e o alto
  float length = 0, width = 0, deep = 0, froth = 0;
};

struct Sky {
  Vec3 sunFrom, sunLight, skyLight, groundLight, backdrop, zenith;
  float disc = 1;  // quanto do disco do sol se vê
  bool dome = false;
  float clouds = 0, haze = 0;
  std::string photo, photoNext;  // PNG; vazio, não há
  float photoTurn = 0, photoNextTurn = 0, photoMix = 0, photoPower = 1;
  std::string around, aroundNext;  // .hdr; a luz de cada uma das duas fotos
  float aroundPower = 1;
  float hazeStart = 0, hazeDrop = 0, hazeMost = 1, hazeGlow = 0;
  Vec3 hazeTint{1, 1, 1};
  float bend = 0;  // 1 sobre o raio do planeta; 0 = plano
  float rays = 0;  // os raios do sol entre as coisas
};

// A camada de nuvens. Os campos são os do componente sky.
struct CloudLayer {
  float base = 0, top = 0, cover = 0, thick = 0, size = 1, shadow = 0;
  Vec3 tint{1, 1, 1}, wind;
};

// O que há para desenhar neste passo, tirado do estado. O desenho nunca escreve de volta.
struct Scene {
  View view;
  Sky sky;
  CloudLayer clouds;
  Grade grade;
  Shade shade;
  Mist mist;
  Lens lens;
  ScreenLook screen;
  std::vector<Look> looks;
  std::vector<Lamp> lamps;
  std::vector<Emitter> emitters;
  std::vector<Fog> fogs;
  std::vector<Decal> decals;
  std::vector<Pool> pools;
  std::vector<Ripple> ripples;
  std::vector<Sea> seas;
  Swells swells;
  std::vector<WakePoint> wakes;  // de cada rastro, do mais novo ao mais velho
  std::vector<Hull> hulls;
  double seconds = 0;  // desde o começo da partida
};

// O que a aparência leva de um passo para o outro, e não está no mundo.
struct Followed {
  std::span<const FigurePose> poses;   // as dos objetos que seguem ossos
  std::span<const SparkTrail> trails;  // as das partículas que batem
};
[[nodiscard]] Result<Scene> readScene(const World& world, const Followed& followed);

}  // namespace adam
