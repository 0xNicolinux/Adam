#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "base/image.hpp"
#include "estado/model.hpp"
#include "estado/schema.hpp"
#include "gpu/gpu.hpp"
#include "render/levels.hpp"
#include "render/matrix.hpp"
#include "render/pack.hpp"
#include "render/scene.hpp"
#include "render/shrink.hpp"
#include "render/timeline.hpp"

namespace {

using adam::Image;
using adam::Scene;
using adam::Vec3;

Image filled(std::uint32_t width, std::uint32_t height, const std::vector<std::uint8_t>& cells) {
  Image image{.extent = {.width = width, .height = height}, .rgba = {}};
  for (std::size_t i = 0; i < std::size_t{width} * height; ++i) {
    const std::size_t from = (i % (cells.size() / 4)) * 4;
    for (std::size_t c = 0; c < 4; ++c) image.rgba.push_back(cells[from + c]);
  }
  return image;
}

Scene sceneAt(float x) {
  Scene scene;
  scene.view = {.eye = {x, 0, 10}, .toward = {x, 0, 0}, .lens = 40};
  scene.looks.push_back({.id = {.slot = 1, .generation = 1},
                         .at = {x, 0, 0},
                         .rows = adam::placement({x, 0, 0}, {}, {1, 1, 1})});
  return scene;
}

// Um chão quadrado de 2 m com lados divididos em side e ondas de altura bump.
adam::ModelPart ground(std::uint32_t side, float bump) {
  adam::ModelPart part;
  for (std::uint32_t i = 0; i < (side + 1) * (side + 1); ++i) {
    const float u = static_cast<float>(i % (side + 1)) / static_cast<float>(side);
    const std::uint32_t row = i / (side + 1);
    const float v = static_cast<float>(row) / static_cast<float>(side);
    part.vertices.push_back({.at = {(u * 2) - 1, bump * std::sin(u * 40) * std::sin(v * 40), (v * 2) - 1},
                             .u = u,
                             .normal = {0, 1, 0},
                             .v = v});
  }
  for (std::uint32_t z = 0; z < side; ++z) {
    for (std::uint32_t x = 0; x < side; ++x) {
      const std::uint32_t a = (z * (side + 1)) + x;
      const std::uint32_t below = a + side + 1;
      for (const std::uint32_t one : {a, below, a + 1, a + 1, below, below + 1}) part.indices.push_back(one);
    }
  }
  return part;
}

}  // namespace

TEST_CASE("a malha de longe tem menos triângulos, e as beiradas ficam") {
  const adam::ModelPart part = ground(64, 0.01F);
  const adam::Levels levels = adam::simplified(part, 1.5F);
  REQUIRE(levels.all.size() >= 3);
  CHECK(levels.all.front().count == part.indices.size());
  CHECK(levels.all.front().error == 0);
  for (std::size_t i = 1; i < levels.all.size(); ++i) {
    CHECK(levels.all[i].count < levels.all[i - 1].count);
    CHECK(levels.all[i].error >= levels.all[i - 1].error);
    CHECK(levels.all[i].error > 0);
    // Sem uma quina, o chão vizinho mostraria uma fresta.
    for (const std::uint32_t corner : {0U, 64U, 64U * 65U, (65U * 65U) - 1}) {
      const auto from = levels.indices.begin() + levels.all[i].first;
      CHECK(std::find(from, from + levels.all[i].count, corner) != from + levels.all[i].count);
    }
  }
}

TEST_CASE("uma malha simples não ganha outras versões") {
  CHECK(adam::simplified(ground(4, 0), 1.5F).all.size() == 1);
}

TEST_CASE("uma imagem sem furos é reconhecida, também depois de comprimida") {
  std::vector<std::uint8_t> cells;
  for (std::uint32_t i = 0; i < 1021; ++i) {
    for (const std::uint32_t c : {i % 251, (i * 7) % 253, (i * 13) % 241, 255U})
      cells.push_back(static_cast<std::uint8_t>(c));
  }
  Image image = filled(256, 256, cells);
  CHECK(adam::isWhole(image));
  const auto packed = [&image] {
    return adam::pack({image}, adam::Meaning::color).value_or(adam::PackedImage{});
  };
  CHECK(adam::isWhole(packed()));
  image.rgba[(std::size_t{100} * 256 + 100) * 4 + 3] = 0;
  CHECK_FALSE(adam::isWhole(image));
  CHECK_FALSE(packed().bytes.empty());
  CHECK_FALSE(adam::isWhole(packed()));
}

TEST_CASE("a metade de uma imagem é a média da luz, até um ponto só") {
  // Colunas brancas e pretas: metade da luz é 188 na curva da tela, e não 128.
  const auto levels = adam::shrink(filled(6, 5, {255, 255, 255, 255, 0, 0, 0, 255}), adam::Meaning::color);
  REQUIRE(levels.size() == 3);
  CHECK(levels[1].extent == adam::Extent{.width = 3, .height = 2});
  CHECK(levels[2].extent == adam::Extent{.width = 1, .height = 1});
  CHECK(std::abs(levels[1].rgba[0] - 188) <= 1);
  const auto directions =
      adam::shrink(filled(4, 4, {255, 255, 255, 255, 0, 0, 0, 255}), adam::Meaning::relief);
  CHECK(std::abs(directions[1].rgba[0] - 128) <= 1);
}

TEST_CASE("o que é transparente não escurece a borda nem some ao longe") {
  // Um ponto vermelho a cada quatro; os outros são pretos e invisíveis.
  const std::vector<std::uint8_t> cells = {255, 0, 0, 255, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
  const auto levels = adam::shrink(filled(8, 8, cells), adam::Meaning::color);
  for (const Image& level : levels) {
    for (std::size_t i = 0; i < level.rgba.size(); i += 4) CHECK(level.rgba[i] == 255);
  }
  std::size_t seen = 0;
  for (std::size_t i = 3; i < levels[1].rgba.size(); i += 4) seen += levels[1].rgba[i] >= 127 ? 1 : 0;
  CHECK(seen > 0);
}

TEST_CASE("na interface, a parte opaca de uma imagem continua opaca ao encolher") {
  // Uma chapa opaca com um quarto da largura transparente.
  std::vector<std::uint8_t> cells(std::size_t{64} * 4, 255);
  for (std::size_t i = 0; i < 16; ++i) cells[(i * 4) + 3] = 0;
  const auto levels = adam::shrink(filled(64, 64, cells), adam::Meaning::color, adam::Holes::plain);
  for (std::size_t i = 1; i <= 3; ++i) CHECK(levels[i].rgba[levels[i].rgba.size() - 1] == 255);
  CHECK(levels[3].rgba[3] == 0);
}

TEST_CASE("entre dois passos, tudo fica no meio do caminho") {
  adam::Timeline timeline;
  CHECK(timeline.at(sceneAt(0), 10, 0.5F).looks[0].at.x == 0);  // ainda não há passo anterior
  const Scene middle = timeline.at(sceneAt(1), 11, 0.25F);
  CHECK(middle.looks[0].at.x == doctest::Approx(0.25F));
  CHECK(middle.looks[0].rows[0][3] == doctest::Approx(0.25F));
  CHECK(middle.view.eye.x == doctest::Approx(0.25F));
  CHECK(timeline.at(sceneAt(1), 11, 1).looks[0].at.x == 1);
  // Dois passos de uma vez: metade do último é três quartos do caminho.
  CHECK(timeline.at(sceneAt(3), 13, 0.5F).looks[0].at.x == doctest::Approx(2.5F));
}

TEST_CASE("a câmera inclinada para a direita vê o horizonte descer para a esquerda") {
  const adam::Matrix reta = adam::lookAt({0, 0, 10}, {});
  const adam::Matrix torta = adam::lookAt({0, 0, 10}, {}, 90);
  CHECK(reta[0][0] == doctest::Approx(1));
  // Um quarto de volta: o que estava à direita aparece em cima, e o que estava em cima, à esquerda.
  CHECK(torta[1][0] == doctest::Approx(1));
  CHECK(torta[0][1] == doctest::Approx(-1));
  CHECK(torta[2][2] == doctest::Approx(1));
}

TEST_CASE("quem pula não desliza") {
  adam::Timeline timeline;
  (void)timeline.at(sceneAt(0), 0, 1);
  CHECK(timeline.at(sceneAt(50), 1, 0.5F).looks[0].at.x == 50);
  Scene other = sceneAt(51);
  other.looks[0].id.generation = 3;  // outro objeto, no mesmo lugar da memória
  CHECK(timeline.at(other, 2, 0.5F).looks[0].at.x == 51);
}

TEST_CASE("quem vai a 300 metros por segundo desliza, e um corte nessa velocidade ainda corta") {
  adam::Timeline timeline;
  float x = 0;
  std::uint64_t frame = 0;
  // A câmera acelera meio metro por passo até andar 5 em cada um, com o avião junto.
  for (int half = 0; half <= 10; ++half)
    (void)timeline.at(sceneAt(x += static_cast<float>(half) / 2), ++frame, 1);
  const Scene middle = timeline.at(sceneAt(x + 5), ++frame, 0.5F);
  CHECK(middle.looks[0].at.x == doctest::Approx(x + 2.5F));
  CHECK(middle.view.eye.x == doctest::Approx(x + 2.5F));
  CHECK(timeline.at(sceneAt(x + 200), ++frame, 0.5F).view.eye.x == x + 200);
}

TEST_CASE("uma imagem grande ocupa um quarto da memória e volta igual do arquivo") {
  std::vector<std::uint8_t> cells;
  for (std::uint32_t i = 0; i < 1024; ++i) {
    for (const std::uint32_t c : {i, i / 4, i * 3, 255U}) cells.push_back(static_cast<std::uint8_t>(c));
  }
  const auto levels = adam::shrink(filled(258, 300, cells), adam::Meaning::color);
  const adam::PackedImage packed = adam::pack(levels, adam::Meaning::color).value_or(adam::PackedImage{});
  REQUIRE_FALSE(packed.bytes.empty());
  CHECK(packed.bytes.size() < std::size_t{258} * 300 * 4 / 2);
  const std::string file = adam::written(packed);
  const adam::PackedImage back = adam::readPacked(file).value_or(adam::PackedImage{});
  CHECK(back.bytes == packed.bytes);
  CHECK(back.extent == packed.extent);
  CHECK(back.format == packed.format);
  CHECK_FALSE(adam::readPacked(file.substr(0, file.size() - 1)));
  CHECK_FALSE(adam::readPacked(std::string(file.size(), '\x7f')));
}

TEST_CASE("pixel art e imagem pequena ficam como estão") {
  const std::vector<std::uint8_t> cells = {200, 40, 40, 255, 20, 90, 60, 255};
  CHECK_FALSE(adam::pack({filled(512, 512, cells)}, adam::Meaning::color));
  CHECK_FALSE(adam::pack({filled(64, 64, cells)}, adam::Meaning::relief));
}
