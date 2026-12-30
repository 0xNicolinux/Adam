#include "estado/block_map.hpp"

#include <cstddef>
#include <string>
#include <vector>

#include "estado/schema.hpp"

namespace adam {

Vec3 cellCenter(const BlockMap& map, std::size_t layer, std::size_t row, std::size_t column) {
  const float across = (static_cast<float>(column) + 0.5F) * map.size;
  const auto up = static_cast<float>(layer);
  if (map.floor) return {across, (up + 0.5F) * map.depth, (static_cast<float>(row) + 0.5F) * map.size};
  // Em 2D a primeira camada passa por z = 0, onde os corpos flat andam; as outras ficam atrás.
  const float spacing = map.depth > 0 ? map.depth : 0.02F;
  const std::size_t rows = map.layers[layer].size();
  return {across, (static_cast<float>(rows - row) - 0.5F) * map.size, -up * spacing};
}

std::vector<Vec3> placesOf(const BlockMap& map, char mark) {
  std::vector<Vec3> out;
  for (std::size_t layer = 0; layer < map.layers.size(); ++layer) {
    for (std::size_t row = 0; row < map.layers[layer].size(); ++row) {
      const std::string& line = map.layers[layer][row];
      for (std::size_t column = 0; column < line.size(); ++column) {
        if (line[column] == mark) out.push_back(cellCenter(map, layer, row, column));
      }
    }
  }
  return out;
}

}  // namespace adam
