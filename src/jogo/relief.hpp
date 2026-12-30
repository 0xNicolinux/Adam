#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/error.hpp"
#include "base/png.hpp"
#include "estado/model.hpp"
#include "estado/terrain.hpp"

namespace adam {

// Quanto cada ponto de um pedaço de terreno subiu ou desceu, em metros. Vai um ponto além de cada borda, para
// a luz emendar com a do vizinho.
class Dents {
 public:
  explicit Dents(std::uint32_t side)
      : line_(static_cast<int>(side) + 3), steps_((std::size_t{side} + 3) * (std::size_t{side} + 3)) {}

  // Os pontos vão de -1 a side + 1.
  [[nodiscard]] float at(int x, int z) const { return static_cast<float>(steps_[place(x, z)]) * unit; }
  // Muda a altura de um ponto. O que passa do limite fica nele.
  void add(int x, int z, float metres);
  [[nodiscard]] int line() const { return line_; }

  // Em letras e números, para caber no nome do pedaço; vazio se nada mudou.
  [[nodiscard]] std::string text() const;
  // Falso se o texto não é de um pedaço deste tamanho.
  [[nodiscard]] bool read(std::string_view text);

 private:
  static constexpr float unit = 0.01F;
  static constexpr int most = 2000;  // vinte metros para cada lado
  [[nodiscard]] std::size_t place(int x, int z) const {
    return (static_cast<std::size_t>(z + 1) * static_cast<std::size_t>(line_)) +
           static_cast<std::size_t>(x + 1);
  }

  int line_;
  std::vector<std::int16_t> steps_;
};

// As alturas de um terreno, em metros, já lidas da imagem e cortadas.
class Relief {
 public:
  static Result<Relief> read(const Terrain& terrain, const std::string& file);

  [[nodiscard]] const std::string& file() const { return file_; }  // a imagem das alturas
  [[nodiscard]] const Ground& ground() const { return ground_; }
  [[nodiscard]] const std::vector<Bore>& caves() const { return caves_; }
  [[nodiscard]] const TerrainCut& cut() const { return cut_; }
  [[nodiscard]] float stepX() const { return stepX_; }
  [[nodiscard]] float stepZ() const { return stepZ_; }
  // Lado de cada pedaço em que ele é desenhado, em quadrados.
  [[nodiscard]] std::uint32_t side() const { return std::max(32U, std::max(cut_.columns, cut_.rows) / 16); }

  // column e row contam a partir do canto do corte.
  [[nodiscard]] float height(std::uint32_t column, std::uint32_t row) const {
    return at(static_cast<std::int64_t>(cut_.column) + column, static_cast<std::int64_t>(cut_.row) + row);
  }
  // O ponto x, z do pedaço que começa em column e row. Com dents, o pedaço mudou.
  [[nodiscard]] Vertex vertex(std::uint32_t column, std::uint32_t row, int x, int z,
                              const Dents* dents) const;

 private:
  Relief(const Terrain& terrain, Heights heights, const TerrainCut& cut)
      : heights_(std::move(heights)),
        file_(terrain.heights),
        ground_(terrain.ground),
        caves_(terrain.caves),
        cut_(cut),
        tall_(terrain.size.y),
        stepX_(terrain.size.x / static_cast<float>(heights_.extent.width - 1)),
        stepZ_(terrain.size.z / static_cast<float>(heights_.extent.height - 1)) {}

  [[nodiscard]] float at(std::int64_t x, std::int64_t z) const {
    const auto column = std::clamp<std::int64_t>(x, 0, heights_.extent.width - 1);
    const auto row = std::clamp<std::int64_t>(z, 0, heights_.extent.height - 1);
    return heights_.values[static_cast<std::size_t>((row * heights_.extent.width) + column)] * tall_;
  }

  Heights heights_;
  std::string file_;
  Ground ground_;
  std::vector<Bore> caves_;
  TerrainCut cut_;
  float tall_, stepX_, stepZ_;
};

}  // namespace adam
