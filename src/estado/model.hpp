#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "base/error.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"

namespace adam {

// Igual a Vertex em render/shaders/scene.slang.
struct Vertex {
  Vec3 at;
  float u = 0;
  Vec3 normal;
  float v = 0;
};

// Os até quatro ossos que levam um vértice, e quanto cada um pesa, de 0 a 65535. Igual a Hold no shader.
struct Hold {
  std::array<std::uint16_t, 4> joints{};
  std::array<std::uint16_t, 4> weights{};
};
static_assert(sizeof(Hold) == 16);

// Um pedaço do modelo com um material só.
struct ModelPart {
  std::vector<Vertex> vertices;
  std::vector<Hold> holds;  // vazio: não segue osso nenhum
  std::vector<std::uint32_t> indices;
  // Em ModelFile::images. finish: o verde multiplica o quanto é fosco, e o azul, metal.
  std::optional<std::size_t> image, relief, finish;
  Vec3 tint{1, 1, 1};
  float gloss = 0;  // de fosco, 0, a espelho, 1
  float metal = 0;
  bool repeats = false;  // o desenho passa da borda das imagens, que se repetem
  float soft = 0;        // quanto a luz atravessa a beirada da sombra, como na pele
};

// Um osso que ninguém move: fica entre from e to, para a dobra não murchar e a torção se repartir.
struct Helper {
  std::size_t from = 0, to = 0;
  float swing = 0, twist = 0;  // quanto ele acompanha to, de 0 a 1, ao dobrar e ao torcer
};

struct Joint {
  std::string name;
  std::optional<std::size_t> parent;  // sempre vem antes na lista
  Placed rest;                        // em relação ao pai
  // Misturando movimentos, a ponta do membro fica onde eles a puseram, e as duas juntas acima se ajeitam.
  bool planted = false;
  std::optional<Helper> helper;
  float gaze = 0;  // que parte do que falta para olhar um ponto este osso vira; o último da lista é a cabeça
};

// Uma parte firme do corpo, onde os fios esbarram: dois pontos em relação ao osso, e o raio em volta deles.
struct Capsule {
  std::size_t joint = 0;
  Vec3 a, b;
  float radius = 0;
};

// Um ponto de um fio, no lugar de um osso.
struct Bead {
  std::size_t joint = 0;
  float pull = 0;  // com que força volta à pose, em hertz; abaixo de zero, não sai dela
  float mass = 1;
  float stray = 1000;  // o mais que ele se afasta da pose, em metros
};

// Cabelo, cordão ou barra de roupa: ossos em fila que a física leva em vez da pose.
struct Strand {
  std::vector<Bead> beads;
  bool closed = false;  // o último se liga ao primeiro, como em um colar
  float calm = 0;       // quanto do balanço em relação ao corpo se perde por segundo
  float air = 0;        // e quanto do movimento em relação ao ar: é o que o joga para trás na corrida
  float fall = 1;       // quanto do peso ele sente
  float radius = 0;
  std::vector<std::size_t> hits;  // em ModelFile::capsules
};

// Dois ossos de fios diferentes que mantêm a distância, como na volta de uma perna de bermuda.
struct Tie {
  std::size_t a = 0, b = 0;
};

// Um movimento, já em quadros de tempo igual.
struct Clip {
  static constexpr float rate = 60;
  std::string name;
  std::size_t frames = 0;
  std::vector<Placed> keys;  // frames vezes a lista de ossos, em relação ao pai
};

// Um movimento de sprite: pedaços do modelo que aparecem um de cada vez.
struct Reel {
  std::string name;
  std::size_t first = 0, count = 0;  // em ModelFile::parts
  float rate = 10;                   // por segundo
};

// De onde a onde algo passa de nada a tudo.
struct Span {
  float from = 0, to = 0;
};

// Uma textura do chão. Cobre as de baixo onde slope, above e paint deixam; sem nenhum deles, cobre tudo.
struct GroundLayer {
  std::string image, relief;  // PNGs na pasta do jogo, que se repetem
  float scale = 4;            // quantos metros a imagem ocupa
  float gloss = 0;
  std::optional<Span> slope;  // pela inclinação, em graus
  std::optional<Span> above;  // pela altura, em metros a partir da base
  std::uint32_t paint = 0;    // pela imagem pintada: 1, vermelho; 2, verde; 3, azul; 4 a 6, os da segunda
};
constexpr std::size_t maxGroundLayers = 8;
constexpr std::size_t maxGroundPaints = 2;

// O material de um terreno.
struct Ground {
  // PNGs do tamanho do terreno, em que cada cor pinta uma textura; vazio, não há.
  std::array<std::string, maxGroundPaints> paints;
  std::vector<GroundLayer> layers;
};

// Um arquivo de modelo inteiro. Ninguém o muda depois de lido.
struct ModelFile {
  std::vector<ModelPart> parts;
  std::vector<std::string> images;  // PNG
  std::string imagesFrom;           // o modelo de que vêm as imagens; vazio: dele mesmo
  std::vector<Joint> joints;
  std::vector<Rows> toJoint;  // do modelo em repouso para cada osso
  std::vector<Capsule> capsules;
  std::vector<Strand> strands;  // na ordem do cálculo: um fio pode pender de outro anterior
  std::vector<Tie> ties;
  std::vector<Clip> clips;
  std::vector<Reel> reels;       // só em um sprite
  std::optional<Ground> ground;  // se ele for um terreno
};

// Um chão em quadrados iguais: a altura de cada ponto, linha por linha, da mais longe à mais perto.
struct HeightGrid {
  std::size_t columns = 0, rows = 0;  // de pontos
  float stepX = 1, stepZ = 1;
  std::vector<float> heights;
};

// Só os triângulos de um modelo, para a física. Um terreno vem como grid, sem triângulos.
struct Solid {
  std::vector<Vec3> points;
  std::vector<std::uint32_t> indices;
  std::optional<HeightGrid> grid;
};
// Acha os triângulos de um arquivo de modelo da pasta do jogo.
using FindSolid = std::function<Result<Solid>(const std::string& name)>;

// Como um objeto aparece neste passo.
struct FigurePose {
  EntityId id;
  std::vector<Rows> bones;               // prontos para mover os vértices do repouso
  std::optional<Rows> base = {};         // o modelo em relação ao objeto: para onde ele olha e onde pisa
  std::optional<std::size_t> part = {};  // em um sprite, o único pedaço que aparece
};

}  // namespace adam
