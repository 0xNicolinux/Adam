#include "fisica/floors.hpp"

#include <Jolt/Geometry/AABox.h>
#include <Jolt/Math/Float3.h>
#include <Jolt/Math/MathTypes.h>
#include <Jolt/Math/Vec3.h>
#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Body/BodyID.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseQuery.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/ObjectLayer.h>
#include <Jolt/Physics/Collision/Shape/Shape.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

#include "fisica/jolt_world.hpp"
#include "fisica/pairs.hpp"

namespace adam {
namespace {

constexpr float farAway = 1e7F;

struct Corner {
  float x = 0, y = 0, z = 0;
};
using Triangle = std::array<Corner, 3>;

// Um pedaço de triângulo cortado por até quatro retas: tem no máximo sete cantos.
struct Piece {
  std::array<Corner, 8> corners;
  std::size_t count = 0;
  void add(Corner corner) { corners[count++] = corner; }
};

// Fica com o lado em que sign * (eixo - edge) é positivo.
Piece cut(const Piece& piece, float Corner::* axis, float edge, float sign) {
  Piece out;
  for (std::size_t i = 0; i < piece.count; ++i) {
    const Corner& a = piece.corners[i];
    const Corner& b = piece.corners[(i + 1) % piece.count];
    const float da = sign * (a.*axis - edge);
    const float db = sign * (b.*axis - edge);
    if (da >= 0) out.add(a);
    if ((da > 0 && db < 0) || (da < 0 && db > 0)) {
      const float t = da / (da - db);
      Corner mid{.x = a.x + ((b.x - a.x) * t), .y = a.y + ((b.y - a.y) * t), .z = a.z + ((b.z - a.z) * t)};
      mid.*axis = edge;
      out.add(mid);
    }
  }
  return out;
}

using Columns3 = std::vector<std::vector<Slab>>;

// Risca triângulos nas colunas de um quadrado.
class Raster {
 public:
  Raster(const FloorKind& kind, int column, int row)
      : kind_(kind),
        left_(kind.start(column * FloorTile::side)),
        top_(kind.start(row * FloorTile::side)),
        columns_(std::size_t{FloorTile::side} * FloorTile::side) {}

  // No mundo, a região deste quadrado.
  [[nodiscard]] JPH::AABox box() const {
    const float wide = FloorTile::side * kind_.cell;
    if (kind_.sideways)
      return {JPH::Vec3(left_, top_, -farAway), JPH::Vec3(left_ + wide, top_ + wide, farAway)};
    return {JPH::Vec3(left_, -farAway, top_), JPH::Vec3(left_ + wide, farAway, top_ + wide)};
  }

  void draw(const JPH::Body& body, bool thin) {
    const JPH::Shape& shape = *body.GetShape();
    // Os que não são malha são cheios por dentro.
    const bool full =
        shape.GetType() == JPH::EShapeType::Convex || shape.GetSubType() == JPH::EShapeSubType::Scaled;
    std::vector<std::optional<Slab>> whole(full ? columns_.size() : 0);
    JPH::Shape::GetTrianglesContext context;
    shape.GetTrianglesStart(context, box(), body.GetCenterOfMassPosition(), body.GetRotation(),
                            JPH::Vec3::sOne());
    std::array<JPH::Float3, std::size_t{3} * 256> points{};
    while (const int count = shape.GetTrianglesNext(context, 256, points.data())) {
      for (std::size_t i = 0; std::cmp_less(i, count); ++i) {
        const JPH::Vec3 a(points[i * 3]);
        const JPH::Vec3 b(points[(i * 3) + 1]);
        const JPH::Vec3 c(points[(i * 3) + 2]);
        const JPH::Vec3 normal = (b - a).Cross(c - a).NormalizedOr(JPH::Vec3::sZero());
        const bool stands = !kind_.sideways && normal.GetY() >= kind_.cosSlope;
        const float up = normal.GetY();
        const float steep = stands ? std::sqrt(std::max(1 - (up * up), 0.0F)) / std::max(up, 0.1F) : 0;
        each({turned(a), turned(b), turned(c)}, [&](std::size_t place, float low, float high) {
          const Slab block{.low = low, .high = high, .stands = stands, .steep = steep, .thin = thin};
          if (!full) {
            columns_[place].push_back(block);
          } else if (auto& known = whole[place]; !known) {
            known = block;
          } else {
            known = merged(*known, block);
          }
        });
      }
    }
    for (std::size_t i = 0; i < whole.size(); ++i) {
      if (const auto& block = whole[i]) columns_[i].push_back(*block);
    }
  }

  // As colunas, com os trechos que se tocam já unidos. A ordem em que foram riscados não conta.
  [[nodiscard]] Columns3 done() && {
    for (std::vector<Slab>& column : columns_) {
      std::ranges::sort(column, {},
                        [](const Slab& b) { return std::tuple(b.low, b.high, b.stands, b.steep, b.thin); });
      std::vector<Slab> joined;
      for (const Slab& block : column) {
        const bool touches = !joined.empty() && block.low <= joined.back().high + 0.01F;
        if (touches && joined.back().thin == block.thin) {
          joined.back() = merged(joined.back(), block);
        } else {
          joined.push_back(block);
        }
      }
      column = std::move(joined);
    }
    return std::move(columns_);
  }

 private:
  static Slab merged(const Slab& a, const Slab& b) {
    // Quem manda no alto é o mais alto; quase na mesma altura, basta um deles servir de chão.
    const bool level = std::abs(a.high - b.high) < 0.03F;
    return {.low = std::min(a.low, b.low),
            .high = std::max(a.high, b.high),
            .stands = level ? a.stands || b.stands : (a.high > b.high ? a.stands : b.stands),
            .steep = level ? std::max(a.steep, b.steep) : (a.high > b.high ? a.steep : b.steep),
            .thin = a.thin && b.thin};
  }

  [[nodiscard]] Corner turned(JPH::Vec3Arg p) const {
    if (kind_.sideways) return {.x = p.GetX(), .y = p.GetZ(), .z = p.GetY()};
    return {.x = p.GetX(), .y = p.GetY(), .z = p.GetZ()};
  }

  [[nodiscard]] int cellOf(float at, float start) const {
    return static_cast<int>(
        std::clamp(std::floor((at - start) / kind_.cell), -1.0F, static_cast<float>(FloorTile::side)));
  }

  // Chama put com cada coluna que o triângulo cruza, e entre que alturas.
  template <class Put>
  void each(const Triangle& triangle, Put put) const {
    const auto [nearZ, farZ] = std::ranges::minmax(triangle, {}, &Corner::z);
    const int firstRow = std::max(cellOf(nearZ.z, top_), 0);
    const int lastRow = std::min(cellOf(farZ.z, top_), FloorTile::side - 1);
    Piece whole;
    for (const Corner& corner : triangle) whole.add(corner);
    for (int row = firstRow; row <= lastRow; ++row) {
      const float z = top_ + (static_cast<float>(row) * kind_.cell);
      const Piece strip = cut(cut(whole, &Corner::z, z, 1), &Corner::z, z + kind_.cell, -1);
      if (strip.count < 3) continue;
      const auto corners = std::span(strip.corners).first(strip.count);
      const auto [nearX, farX] = std::ranges::minmax(corners, {}, &Corner::x);
      const int firstColumn = std::max(cellOf(nearX.x, left_), 0);
      const int lastColumn = std::min(cellOf(farX.x, left_), FloorTile::side - 1);
      for (int column = firstColumn; column <= lastColumn; ++column) {
        const float x = left_ + (static_cast<float>(column) * kind_.cell);
        const Piece piece = cut(cut(strip, &Corner::x, x, 1), &Corner::x, x + kind_.cell, -1);
        if (piece.count < 3) continue;
        // Encostar na divisa não é entrar na coluna.
        const auto inside = std::span(piece.corners).first(piece.count);
        const auto [lowX, highX] = std::ranges::minmax(inside, {}, &Corner::x);
        const auto [lowZ, highZ] = std::ranges::minmax(inside, {}, &Corner::z);
        if (std::max(highX.x - lowX.x, highZ.z - lowZ.z) < kind_.cell * 0.01F) continue;
        const auto [low, high] = std::ranges::minmax(inside, {}, &Corner::y);
        put((static_cast<std::size_t>(row) * FloorTile::side) + static_cast<std::size_t>(column), low.y,
            high.y);
      }
    }
  }
  FloorKind kind_;
  float left_, top_;
  Columns3 columns_;
};

}  // namespace

const FloorTile& Floors::tile(const FloorKind& kind, int column, int row) {
  Tiles& tiles = kinds_[kind];
  if (const auto known = tiles.find({column, row}); known != tiles.end()) return *known->second;
  ++count_;
  return *tiles.emplace(std::pair(column, row), build(kind, column, row)).first->second;
}

std::unique_ptr<FloorTile> Floors::build(const FloorKind& kind, int column, int row) const {
  Raster raster(kind, column, row);
  JPH::AllHitCollisionCollector<JPH::CollideShapeBodyCollector> found;
  jolt_.system.GetBroadPhaseQuery().CollideAABox(raster.box(), found, {},
                                                 JPH::SpecifiedObjectLayerFilter(fixedLayer));
  for (const JPH::BodyID& id : found.mHits) {
    const JPH::Body* const body = jolt_.system.GetBodyLockInterfaceNoLock().TryGetBody(id);
    if (body == nullptr || body->IsSensor()) continue;
    const PairRules::Traits& traits = jolt_.rules->of(slotOf(*body));
    if ((traits.groups & kind.ignores) == 0) raster.draw(*body, traits.oneWay);
  }
  auto tile = std::make_unique<FloorTile>();
  for (const std::vector<Slab>& blocks : std::move(raster).done()) {
    tile->firsts_.push_back(static_cast<std::uint32_t>(tile->blocks_.size()));
    tile->blocks_.insert(tile->blocks_.end(), blocks.begin(), blocks.end());
  }
  tile->firsts_.push_back(static_cast<std::uint32_t>(tile->blocks_.size()));
  return tile;
}

void Floors::trim() {
  if (count_ <= mostTiles) return;
  kinds_.clear();
  count_ = 0;
}

void Floors::forget(const JPH::AABox& box) {
  for (auto& [kind, tiles] : kinds_) {
    const float wide = FloorTile::side * kind.cell;
    const float low = kind.sideways ? box.mMin.GetY() : box.mMin.GetZ();
    const float high = kind.sideways ? box.mMax.GetY() : box.mMax.GetZ();
    count_ -= std::erase_if(tiles, [&](const auto& item) {
      const float left = kind.start(item.first.first * FloorTile::side);
      const float top = kind.start(item.first.second * FloorTile::side);
      return left <= box.mMax.GetX() && left + wide >= box.mMin.GetX() && top <= high && top + wide >= low;
    });
  }
}

}  // namespace adam
