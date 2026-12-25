#include <doctest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "base/image.hpp"
#include "estado/schema.hpp"
#include "render/matrix.hpp"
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

}  // namespace

TEST_CASE("a metade de uma imagem é a média da luz, até um ponto só") {
  // Colunas brancas e pretas: metade da luz é 188 na curva da tela, e não 128.
  const auto levels = adam::shrink(filled(6, 5, {255, 255, 255, 255, 0, 0, 0, 255}), adam::Meaning::color);
  REQUIRE(levels.size() == 3);
  CHECK(levels[1].extent == adam::Extent{.width = 3, .height = 2});
  CHECK(levels[2].extent == adam::Extent{.width = 1, .height = 1});
  CHECK(std::abs(levels[1].rgba[0] - 188) <= 1);
  const auto directions =
      adam::shrink(filled(4, 4, {255, 255, 255, 255, 0, 0, 0, 255}), adam::Meaning::direction);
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

TEST_CASE("quem pula não desliza") {
  adam::Timeline timeline;
  (void)timeline.at(sceneAt(0), 0, 1);
  CHECK(timeline.at(sceneAt(50), 1, 0.5F).looks[0].at.x == 50);
  Scene other = sceneAt(51);
  other.looks[0].id.generation = 3;  // outro objeto, no mesmo lugar da memória
  CHECK(timeline.at(other, 2, 0.5F).looks[0].at.x == 51);
}
