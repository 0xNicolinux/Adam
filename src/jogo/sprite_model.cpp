#include "jogo/sprite_model.hpp"

#include <expected>
#include <string>
#include <tuple>
#include <utility>

#include "base/error.hpp"
#include "estado/block_map.hpp"
#include "estado/model.hpp"
#include "estado/sprite.hpp"
#include "jogo/tile_sheet.hpp"

namespace adam {

Result<ModelFile> modelOf(const Sprite& sprite, const std::string& image, const std::string& relief) {
  TileSheet sheet(sprite.cellWidth, sprite.cellHeight);
  for (const SpriteClip& clip : sprite.clips) {
    for (const BlockTile tile : clip.frames) sheet.use(tile);
  }
  if (auto done = sheet.arrange(); !done) return std::unexpected(std::move(done).error());
  ModelFile out;
  for (const auto& [png, name] : {std::pair{&image, &sprite.image}, {&relief, &sprite.relief}}) {
    if (png->empty()) continue;
    auto cut = sheet.cut(*png, *name);
    if (!cut) return std::unexpected(std::move(cut).error());
    out.images.push_back(*std::move(cut));
  }
  const float point = sprite.tall / static_cast<float>(sprite.cellHeight);
  const float left = (static_cast<float>(sprite.cellWidth) / -2 - sprite.middle) * point;
  const float right = left + (static_cast<float>(sprite.cellWidth) * point);
  const float bottom = -sprite.foot * point;
  for (const SpriteClip& clip : sprite.clips) {
    out.reels.push_back(
        {.name = clip.name, .first = out.parts.size(), .count = clip.frames.size(), .rate = clip.rate});
    for (const BlockTile tile : clip.frames) {
      ModelPart part;
      for (const auto& [x, y, u, v] : {std::tuple{left, bottom, 0.0F, 1.0F},
                                       {right, bottom, 1.0F, 1.0F},
                                       {right, bottom + sprite.tall, 1.0F, 0.0F},
                                       {left, bottom + sprite.tall, 0.0F, 0.0F}}) {
        const auto [su, sv] = sheet.spot(tile, u, v);
        part.vertices.push_back({.at = {x, y, 0}, .u = su, .normal = {0, 0, 1}, .v = sv});
      }
      part.indices = {0, 1, 2, 0, 2, 3};
      part.image = 0;
      if (out.images.size() > 1) part.relief = 1;
      out.parts.push_back(std::move(part));
    }
  }
  return out;
}

}  // namespace adam
