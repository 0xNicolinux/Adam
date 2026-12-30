#include "fisica/volumes.hpp"

#include <Jolt/Geometry/AABox.h>
#include <Jolt/Geometry/Plane.h>
#include <Jolt/Math/MathTypes.h>
#include <Jolt/Math/Vec3.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/ScaledShape.h>
#include <Jolt/Physics/Collision/Shape/Shape.h>

#include <algorithm>
#include <array>
#include <cstddef>

namespace adam {
namespace {

constexpr float gauss = 0.57735F;

JPH::Vec3 cornerOf(std::size_t part) {
  return {(part & 1U) != 0 ? 1.0F : -1.0F, (part & 2U) != 0 ? 1.0F : -1.0F, (part & 4U) != 0 ? 1.0F : -1.0F};
}

Volume boxed(const JPH::AABox& box) {
  Volume out;
  for (std::size_t i = 0; i < out.parts.size(); ++i) {
    out.parts.at(i) = {.at = box.GetCenter() + (cornerOf(i) * gauss * box.GetExtent()),
                       .half = box.GetExtent() * gauss,
                       .share = 0.125F};
  }
  return out;
}

bool within(const JPH::ConvexHullShape& hull, JPH::Vec3Arg point) {
  return std::ranges::all_of(hull.GetPlanes(),
                             [&](const JPH::Plane& plane) { return plane.SignedDistance(point) <= 0; });
}

// Pontos em grade, contados pelo oitavo da caixa em que caem.
Volume sampled(const JPH::ConvexHullShape& hull, JPH::Vec3Arg scale) {
  constexpr int side = 12;
  const JPH::AABox box = hull.GetLocalBounds();
  std::array<JPH::Vec3, 8> sums;
  std::array<JPH::Vec3, 8> squares;
  std::array<int, 8> counts{};
  sums.fill(JPH::Vec3::sZero());
  squares.fill(JPH::Vec3::sZero());
  int all = 0;
  const auto cell = [](int at) { return ((static_cast<float>(at) + 0.5F) / side * 2) - 1; };
  for (int i = 0; i < side * side * side; ++i) {
    const JPH::Vec3 unit(cell(i % side), cell(i / side % side), cell(i / (side * side)));
    const JPH::Vec3 point = box.GetCenter() + (unit * box.GetExtent());
    if (!within(hull, point)) continue;
    const std::size_t part =
        (unit.GetX() > 0 ? 1U : 0U) + (unit.GetY() > 0 ? 2U : 0U) + (unit.GetZ() > 0 ? 4U : 0U);
    sums.at(part) += point;
    squares.at(part) += point * point;
    ++counts.at(part);
    ++all;
  }
  if (all == 0) return boxed({box.mMin * scale, box.mMax * scale});  // fino como uma folha
  Volume out;
  for (std::size_t i = 0; i < counts.size(); ++i) {
    if (counts.at(i) == 0) continue;
    const auto many = static_cast<float>(counts.at(i));
    const JPH::Vec3 middle = sums.at(i) / many;
    const JPH::Vec3 spread =
        JPH::Vec3::sMax((squares.at(i) / many) - (middle * middle), JPH::Vec3::sZero()).Sqrt();
    const JPH::Vec3 least = box.GetExtent() / static_cast<float>(side);
    // Uma parte cheia, como a de uma caixa, se espalha por meia largura dividida por raiz de três.
    const JPH::Vec3 half = JPH::Vec3::sMax(spread / gauss, least) * (2 * gauss);
    // As partes são grandes: mais longe do meio, cada uma pesa para virar o corpo tanto quanto espalhada.
    out.parts.at(i) = {.at = middle * (2 * gauss) * scale,
                       .half = (half * scale).Abs(),
                       .share = many / static_cast<float>(all)};
  }
  return out;
}

}  // namespace

const Volume& Volumes::of(const JPH::Shape& shape) {
  const JPH::Shape* inner = &shape;
  JPH::Vec3 scale = JPH::Vec3::sReplicate(1);
  if (shape.GetSubType() == JPH::EShapeSubType::Scaled) {
    const auto& scaled = static_cast<const JPH::ScaledShape&>(shape);
    scale = scaled.GetScale();
    inner = scaled.GetInnerShape();
  }
  if (inner->GetSubType() != JPH::EShapeSubType::ConvexHull) {
    box_ = boxed(shape.GetLocalBounds());
    return box_;
  }
  const auto known = known_.find(&shape);
  if (known != known_.end()) return known->second.volume;
  const auto& hull = static_cast<const JPH::ConvexHullShape&>(*inner);
  return known_.emplace(&shape, Known{.shape = &shape, .volume = sampled(hull, scale)}).first->second.volume;
}

void Volumes::tidy() {
  std::erase_if(known_, [](const auto& entry) { return entry.second.shape->GetRefCount() == 1; });
}

}  // namespace adam
