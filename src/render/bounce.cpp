#include "render/bounce.hpp"

#include <cmath>
#include <cstddef>

#include "estado/schema.hpp"
#include "render/cull.hpp"
#include "render/frame_data.hpp"
#include "render/matrix.hpp"
#include "render/scene.hpp"

namespace adam {

void addGrid(const View& view, FrameInput& input) {
  const bool deep = view.lens > 0;
  // Sem perspectiva, o primeiro cubo acompanha o tamanho da vista, em degraus: dois cubos a cobrem inteira.
  const float finest = deep ? 0.125F : std::exp2(std::round(std::log2(view.span / gridSide)));
  const Vec3 ahead = normalized(view.toward - view.eye);
  for (std::size_t level = 0; level < gridLevels; ++level) {
    const float cell = finest * std::exp2(static_cast<float>(level));
    const float side = cell * gridSide;
    // Com perspectiva, quase tudo o que importa está à frente.
    const Vec3 middle = deep ? view.eye + ahead * (side * 0.3F) : view.toward;
    // Anda aos saltos de dois blocos: parados na cena, eles não piscam enquanto a câmera se move.
    const auto snapped = [cell, side](float value) {
      return (std::floor(value / (cell * 2)) * cell * 2) - (side / 2);
    };
    const Vec3 corner{snapped(middle.x), snapped(middle.y), snapped(middle.z)};
    input.grid.cells.at(level) = cell;
    input.grid.corners.at(level) = corner;
    const Vec3 center = corner + Vec3{side / 2, side / 2, side / 2};
    const Matrix box = parallel(side / 2, side / 2, 0, side) * lookAt(center + Vec3{0, 0, side / 2}, center);
    // A malha inteira: em blocos grandes, a versão leve de uma coisa pequena e acesa muda a cor da sala.
    input.blocks.at(level) = pick(input, Sight(box), {}, false, {});
  }
}

}  // namespace adam
