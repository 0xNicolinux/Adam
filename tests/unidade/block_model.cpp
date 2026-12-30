#include "jogo/block_model.hpp"

#include <doctest.h>

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "base/image.hpp"
#include "base/png.hpp"
#include "estado/block_map.hpp"
#include "estado/model.hpp"
#include "must.hpp"

namespace {

// Dezesseis quadrados de um ponto, em 4 por 4; o vermelho diz o número de cada um.
std::string numbered() {
  adam::Image image{.extent = {4, 4}, .rgba = {}};
  for (int i = 0; i < 16; ++i) {
    for (const int c : {i, 0, 0, 255}) image.rgba.push_back(static_cast<std::uint8_t>(c));
  }
  const auto file = must(adam::writePng(image));
  std::string out;
  for (const std::byte b : file) out.push_back(static_cast<char>(b));
  return out;
}

adam::BlockMap mapOf(std::vector<std::string> rows) {
  adam::BlockMap map{.image = "a.png", .cell = 1};
  map.blocks['#'] = {.joins = true};
  map.blocks['/'] = {.shape = adam::BlockShape::rampRight, .tile = {3, 3}, .top = {3, 3}, .side = {3, 3}};
  map.layers.push_back(std::move(rows));
  return map;
}

adam::ModelFile made(const adam::BlockMap& map) {
  return must(adam::modelOf(map, {.image = numbered(), .relief = {}}));
}

std::size_t facesOf(const adam::ModelFile& model) {
  std::size_t indices = 0;
  for (const auto& part : model.parts) indices += part.indices.size();
  return indices / 3;
}

// O número do quadrado que a face da frente em x, y mostra.
int shownAt(const adam::ModelFile& model, float x, float y) {
  const auto sheet = must(adam::readPng(std::as_bytes(std::span(model.images.at(0)))));
  for (const auto& part : model.parts) {
    for (std::size_t i = 0; i + 3 < part.vertices.size(); i += 4) {
      const auto& low = part.vertices[i];
      const auto& high = part.vertices[i + 2];
      if (low.normal.z < 0.5F || low.at.x > x || high.at.x < x || low.at.y > y || high.at.y < y) continue;
      const auto width = static_cast<float>(sheet.extent.width);
      const auto column = static_cast<std::size_t>((low.u + high.u) / 2 * width);
      const auto row =
          static_cast<std::size_t>((low.v + high.v) / 2 * static_cast<float>(sheet.extent.height));
      return sheet.rgba[((row * sheet.extent.width) + column) * 4];
    }
  }
  return -1;
}

}  // namespace

TEST_CASE("o mapa de blocos vira só as faces que aparecem, com o desenho da emenda") {
  // Um bloco tem 12 triângulos; dois encostados perdem as duas faces do meio.
  CHECK(facesOf(made(mapOf({"#"}))) == 12);
  CHECK(facesOf(made(mapOf({"##"}))) == 20);
  // A rampa: duas faces de 1 triângulo e três de 2, menos a de trás, que o bloco esconde.
  CHECK(facesOf(made(mapOf({"/"}))) == 8);
  CHECK(facesOf(made(mapOf({"/#"}))) == 8 - 2 + 12 - 2);

  // Um em cruz com vizinhos dos quatro lados é o 15; a ponta de cima só tem o de baixo.
  const auto cross = made(mapOf({".....", "..#..", ".###.", "..#..", "....."}));
  CHECK(shownAt(cross, 2.5F, 2.5F) == 15);
  CHECK(shownAt(cross, 2.5F, 3.5F) == 4);
  CHECK(shownAt(cross, 1.5F, 2.5F) == 2);
  // As beiradas do mapa contam como vizinho, menos a de cima.
  CHECK(shownAt(made(mapOf({"#"})), 0.5F, 0.5F) == 14);

  // Os pontos são divididos entre os quadrados: sem emendas para um corpo tropeçar.
  const auto solid = adam::solidOf(mapOf({"###"}), false);
  CHECK(solid.points.size() == 16);
  CHECK(solid.indices.size() == 14 * 6);

  // Um mapa largo vira vários pedaços.
  CHECK(made(mapOf({std::string(40, '#')})).parts.size() == 3);
}
