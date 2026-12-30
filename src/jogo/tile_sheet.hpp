#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <utility>

#include "base/error.hpp"
#include "base/image.hpp"
#include "estado/block_map.hpp"

namespace adam {

// Os quadrados que um mapa ou um sprite usa, em uma imagem nova. Cada um repete a própria borda em volta: de
// longe, a placa lê a imagem reduzida, e sem isso a cor do vizinho entraria pelos cantos.
class TileSheet {
 public:
  // A medida de cada quadrado, em pontos.
  TileSheet(std::uint32_t width, std::uint32_t height)
      : width_(width), height_(height), rim_((std::max(width, height) + 1) / 2) {}

  void use(BlockTile tile) { places_.emplace(tile, 0); }
  [[nodiscard]] Result<void> arrange();
  // Um PNG só com os quadrados usados. name aparece nos erros.
  [[nodiscard]] Result<std::string> cut(const std::string& png, const std::string& name) const;
  // Onde um ponto do quadrado foi parar na imagem nova.
  [[nodiscard]] std::pair<float, float> spot(BlockTile tile, float u, float v) const;

 private:
  [[nodiscard]] Extent whole() const {
    return {columns_ * (width_ + (2 * rim_)), rows_ * (height_ + (2 * rim_))};
  }
  [[nodiscard]] std::pair<std::uint32_t, std::uint32_t> corner(std::size_t place) const;
  void copy(const Image& from, BlockTile tile, std::size_t place, Image& to) const;

  std::uint32_t width_, height_, rim_;
  std::uint32_t columns_ = 1, rows_ = 1;
  std::map<BlockTile, std::size_t> places_;
};

}  // namespace adam
