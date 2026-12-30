#include "fisica/shapes.hpp"

#include <Jolt/Core/Array.h>
#include <Jolt/Core/Core.h>
#include <Jolt/Geometry/IndexedTriangle.h>
#include <Jolt/Math/Float3.h>
#include <Jolt/Math/MathTypes.h>
#include <Jolt/Math/Quat.h>
#include <Jolt/Math/Vec3.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/HeightFieldShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/ScaledShape.h>
#include <Jolt/Physics/Collision/Shape/Shape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/PhysicsSettings.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <expected>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/error.hpp"
#include "estado/model.hpp"
#include "estado/schema.hpp"
#include "fisica/rotation.hpp"
#include "fisica/rows.hpp"

namespace adam {
namespace {

// As quinas são arredondadas por dentro; em corpos pequenos, menos.
float roundness(float thin) { return std::min(JPH::cDefaultConvexRadius, thin / 8); }

Result<JPH::ShapeRefC> built(const JPH::ShapeSettings& settings, const std::string& file) {
  const JPH::ShapeSettings::ShapeResult result = settings.Create();
  if (result.IsValid()) return result.Get();
  return std::unexpected(
      Error{std::format("a física não conseguiu usar esta forma: {}", result.GetError().c_str()), file});
}

Result<JPH::ShapeRefC> ramp(Vec3 size) {
  const float x = size.x / 2;
  const float y = size.y / 2;
  const float z = size.z / 2;
  const std::array<JPH::Vec3, 6> corners = {
      {{-x, -y, -z}, {x, -y, -z}, {x, y, -z}, {-x, -y, z}, {x, -y, z}, {x, y, z}}};
  JPH::ConvexHullShapeSettings settings(corners.data(), static_cast<int>(corners.size()),
                                        roundness(std::min({size.x, size.y, size.z})));
  return built(settings, "");
}

Result<JPH::ShapeRefC> hull(const Solid& solid, const std::string& file) {
  JPH::Array<JPH::Vec3> points;
  points.reserve(solid.points.size());
  for (const Vec3 point : solid.points) points.push_back(joltOf(point));
  return built(JPH::ConvexHullShapeSettings(points), file);
}

Result<JPH::ShapeRefC> mesh(const Solid& solid, const std::string& file) {
  JPH::VertexList points;
  points.reserve(solid.points.size());
  for (const Vec3 point : solid.points) points.push_back(JPH::Float3(point.x, point.y, point.z));
  JPH::IndexedTriangleList triangles;
  for (std::size_t i = 0; i + 2 < solid.indices.size(); i += 3) {
    triangles.push_back(JPH::IndexedTriangle(solid.indices[i], solid.indices[i + 1], solid.indices[i + 2]));
  }
  return built(JPH::MeshShapeSettings(std::move(points), std::move(triangles)), file);
}

Result<JPH::ShapeRefC> field(const HeightGrid& grid, const std::string& file) {
  // O Jolt pede um quadrado: o que falta fica sem chão.
  const std::size_t side = std::max({grid.columns, grid.rows, std::size_t{4}});
  std::vector<float> heights(side * side, JPH::HeightFieldShapeConstants::cNoCollisionValue);
  for (std::size_t row = 0; row < grid.rows; ++row) {
    std::copy_n(grid.heights.begin() + static_cast<std::ptrdiff_t>(row * grid.columns), grid.columns,
                heights.begin() + static_cast<std::ptrdiff_t>(row * side));
  }
  JPH::HeightFieldShapeSettings settings(heights.data(), JPH::Vec3::sZero(),
                                         JPH::Vec3(grid.stepX, 1, grid.stepZ),
                                         static_cast<JPH::uint32>(side));
  settings.mBitsPerSample = 16;  // o chão da física fica a menos de um milímetro do desenhado
  return built(settings, file);
}

}  // namespace

Result<JPH::ShapeRefC> Shapes::load(BodyShape shape, const std::string& file) const {
  const auto solid = find_(file);
  if (!solid) return std::unexpected(solid.error());
  if (shape == BodyShape::hull) {
    if (solid->grid) return std::unexpected(Error{"um terreno é shape = \"mesh\", e não hull", file});
    return hull(*solid, file);
  }
  return solid->grid ? field(*solid->grid, file) : mesh(*solid, file);
}

void Shapes::prepare(BodyShape shape, const std::string& file) {
  models_.prepare({file, shape}, [&] { return load(shape, file); });
}

Result<JPH::ShapeRefC> Shapes::make(const BodyBuild& build, const std::string& file) {
  const Vec3 size = build.size;
  switch (build.shape) {
    case BodyShape::sphere:
      return new JPH::SphereShape(size.x / 2);
    case BodyShape::capsule:
      return new JPH::CapsuleShape((size.y - size.x) / 2, size.x / 2);
    case BodyShape::cylinder:
      return new JPH::CylinderShape(size.y / 2, size.x / 2, roundness(std::min(size.x, size.y)));
    case BodyShape::ramp:
      return ramp(size);
    case BodyShape::box:
      return new JPH::BoxShape(joltOf(size) / 2, roundness(std::min({size.x, size.y, size.z})));
    case BodyShape::hull:
    case BodyShape::mesh:
      break;
  }
  // Os pedaços de um mapa que muda têm um nome novo a cada mudança: os antigos não voltam.
  if (file.contains('@')) {
    if (++chunks_ % 256 == 0) models_.forget([](const auto& known) { return known.first.contains('@'); });
  }
  auto whole = models_.get({file, build.shape}, [&] { return load(build.shape, file); });
  if (!whole || size == Vec3{1, 1, 1}) return whole;
  return new JPH::ScaledShape(*whole, joltOf(size));
}

void Shapes::forget(const std::string& file) {
  models_.forget([&](const auto& known) { return isFrom(known.first, file); });
}

bool isFrom(std::string_view solid, std::string_view file) {
  return solid.starts_with(file) &&
         (solid.size() == file.size() || solid[file.size()] == '#' || solid[file.size()] == '@');
}

float reachOf(const JPH::Shape& shape, JPH::QuatArg turn, JPH::Vec3Arg direction) {
  const JPH::Vec3 inside = turn.Conjugated() * direction;
  const float center = shape.GetCenterOfMass().Dot(inside);
  if (shape.GetType() == JPH::EShapeType::Convex) {
    JPH::ConvexShape::SupportBuffer buffer;
    const JPH::ConvexShape::Support* const support =
        static_cast<const JPH::ConvexShape&>(shape).GetSupportFunction(
            JPH::ConvexShape::ESupportMode::IncludeConvexRadius, buffer, JPH::Vec3::sReplicate(1));
    return center + support->GetSupport(inside).Dot(inside);
  }
  return center + shape.GetLocalBounds().GetSupport(inside).Dot(inside);
}

}  // namespace adam
