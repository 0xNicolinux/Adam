#include "render/water.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <numbers>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "base/error.hpp"
#include "estado/schema.hpp"
#include "estado/wave.hpp"
#include "gpu/gpu.hpp"
#include "gpu/types.hpp"
#include "render/frame_data.hpp"
#include "render/lights.hpp"
#include "render/scene.hpp"

namespace adam {
namespace {

using Sample = WaveShape::Sample;

constexpr double farthest = 12;  // espessura a partir da qual a parede é opaca

// Até onde um raio vai, no corte, antes de tocar a água. Vazio se não toca.
std::optional<double> reach(const std::vector<Sample>& line, const Sample& from, double dx, double dy) {
  std::optional<double> least;
  for (std::size_t i = 0; i + 1 < line.size(); ++i) {
    const double ax = line[i].across - from.across;
    const double ay = line[i].height - from.height;
    const double ex = line[i + 1].across - line[i].across;
    const double ey = line[i + 1].height - line[i].height;
    const double cross = (dx * ey) - (dy * ex);
    if (std::abs(cross) < 1e-12) continue;
    const double t = ((ax * ey) - (ay * ex)) / cross;
    const double s = ((ax * dy) - (ay * dx)) / cross;
    if (t > 1e-3 && s >= 0 && s <= 1 && (!least || t < *least)) least = t;
  }
  return least;
}

// Em volta de center as linhas têm passo first; depois dele, cada passo é grow vezes o anterior.
std::vector<float> spread(std::uint32_t even, float first, float grow, float end) {
  std::vector<float> half;
  float at = 0;
  float step = first;
  while (at < end) {
    half.push_back(at);
    if (half.size() > even) step *= grow;
    at += step;
  }
  half.push_back(end);
  return half;
}

constexpr float horizon = 2500;

std::vector<float> columnPlaces() {
  const std::vector<float> half = spread(280, 0.09F, 1.045F, horizon);
  std::vector<float> all;
  for (std::size_t i = half.size() - 1; i > 0; --i) all.push_back(-half[i]);
  all.insert(all.end(), half.begin(), half.end());
  return all;
}

std::vector<float> rowPlaces(std::uint32_t points) {
  constexpr std::uint32_t cuts = 14;
  const std::vector<float> outside = spread(1, 0.5F, 1.12F, horizon);
  std::vector<float> all;
  for (std::size_t i = outside.size() - 1; i > 0; --i) all.push_back(-outside[i]);
  for (std::uint32_t i = 0; i <= (points - 1) * cuts; ++i) {
    all.push_back(static_cast<float>(i) / static_cast<float>(cuts));
  }
  for (std::size_t i = 1; i < outside.size(); ++i) all.push_back(static_cast<float>(points - 1) + outside[i]);
  return all;
}

std::vector<std::uint32_t> grid(std::uint32_t columns, std::uint32_t rows) {
  std::vector<std::uint32_t> indices;
  indices.reserve(std::size_t{columns} * rows * 6);
  for (std::uint32_t r = 0; r + 1 < rows; ++r) {
    for (std::uint32_t c = 0; c + 1 < columns; ++c) {
      const std::uint32_t at = (r * columns) + c;
      for (const std::uint32_t k : {at, at + columns, at + columns + 1, at, at + columns + 1, at + 1}) {
        indices.push_back(k);
      }
    }
  }
  return indices;
}

void addWakes(const Scene& scene, WaterInput& water) {
  const std::vector<WakePoint>& points = scene.wakes;
  float widest = 0;
  auto& [left, back, right, front] = water.data.wakeArea;
  for (std::size_t i = 0; i < points.size(); ++i) {
    const WakePoint& p = points[i];
    const bool joined = i + 1 < points.size() && points[i + 1].trail == p.trail && p.strength > 0 &&
                        points[i + 1].strength > 0;
    water.wakes.push_back({.x = p.x,
                           .skin = p.skin,
                           .breadth = p.breadth,
                           .strength = p.strength,
                           .time = p.time,
                           .joined = joined ? 1U : 0U});
    left = i == 0 ? p.x : std::min(left, p.x);
    back = i == 0 ? p.skin : std::min(back, p.skin);
    right = i == 0 ? p.x : std::max(right, p.x);
    front = i == 0 ? p.skin : std::max(front, p.skin);
    // O alargamento de wakeAt, em shaders/water.slang, com folga.
    widest = std::max(widest, (p.breadth + (p.time * 0.22F)) * 2.5F);
  }
  left -= widest;
  back -= widest;
  right += widest;
  front += widest;
  water.data.wakeCount = static_cast<std::uint32_t>(water.wakes.size());
}

}  // namespace

WaveTraits measure(const WaveShape& shape) {
  constexpr std::uint32_t cuts = WaveShape::skinCuts;
  constexpr int directions = 9;
  WaveTraits out{
      .ages = ((shape.ages() - 1) * 6) + 1, .points = ((shape.points() - 1) * cuts) + 1, .list = {}};
  for (std::uint32_t a = 0; a < out.ages; ++a) {
    std::vector<Sample> line;
    line.reserve(out.points);
    for (std::uint32_t p = 0; p < out.points; ++p) {
      line.push_back(shape.sample(static_cast<double>(p) / cuts, static_cast<double>(a) / 6));
    }
    std::vector<WaveTraits::Point> row(out.points);
    // O comprimento conta a partir da praia, onde a água ainda está parada.
    double along = line.back().across;
    for (std::size_t i = line.size(); i-- > 0;) {
      if (i + 1 < line.size()) {
        along -= std::hypot(line[i + 1].across - line[i].across, line[i + 1].height - line[i].height);
      }
      const Sample& s = line[i];
      const double size = std::max(std::hypot(s.acrossByU, s.heightByU), 1e-9);
      const double nx = -s.heightByU / size;
      const double ny = s.acrossByU / size;
      int open = 0;
      for (int d = 0; d < directions; ++d) {
        const double angle = std::numbers::pi * (d + 0.5) / directions;
        const double dx = std::cos(angle);
        const double dy = std::sin(angle);
        if ((dx * nx) + (dy * ny) > 0 && !reach(line, s, dx, dy)) ++open;
      }
      row[i] = {
          .thickness = static_cast<float>(std::min(reach(line, s, -nx, -ny).value_or(farthest), farthest)),
          .open = static_cast<float>(open) / directions,
          .along = static_cast<float>(along)};
    }
    out.list.insert(out.list.end(), row.begin(), row.end());
  }
  return out;
}

Result<WaterMesh> WaterMesh::make(Gpu& gpu, const WaveShape& shape) {
  const std::vector<float> columns = columnPlaces();
  const std::vector<float> rows = rowPlaces(shape.points());
  const WaveTraits traits = measure(shape);
  std::vector<std::array<float, 4>> net;
  for (const Vec3 p : shape.net()) net.push_back({p.x, p.y, p.z, 0});
  WaterMesh mesh;
  WaterData& data = mesh.data_;
  data.ages = shape.ages();
  data.points = shape.points();
  data.columns = static_cast<std::uint32_t>(columns.size());
  data.rows = static_cast<std::uint32_t>(rows.size());
  data.traitAges = traits.ages;
  data.traitPoints = traits.points;
  const std::vector<std::uint32_t> indices = grid(data.columns, data.rows);
  mesh.buffers_.indexCount = static_cast<std::uint32_t>(indices.size());
  const std::array<std::pair<BufferId*, std::span<const std::byte>>, 5> lists = {
      {{&mesh.buffers_.net, std::as_bytes(std::span(net))},
       {&mesh.buffers_.traits, std::as_bytes(std::span(traits.list))},
       {&mesh.buffers_.us, std::as_bytes(std::span(rows))},
       {&mesh.buffers_.xs, std::as_bytes(std::span(columns))},
       {&mesh.buffers_.indices, std::as_bytes(std::span(indices))}}};
  for (const auto& [target, bytes] : lists) {
    const auto buffer = gpu.buffer(bytes);
    if (!buffer) return std::unexpected(buffer.error());
    *target = *buffer;
  }
  return mesh;
}

void WaterMesh::place(const Scene& scene, const Sea& sea, FrameInput& input) const {
  WaterData data = data_;
  data.at = sea.at;
  data.age = sea.age;
  data.peel = sea.peel;
  data.travel = sea.travel;
  data.aging = sea.aging;
  data.clarity = sea.clarity;
  data.seabed = sea.seabed;
  data.deep = sea.deep;
  data.shallow = sea.shallow;
  // Anda aos saltos do tamanho de uma coluna, para os vértices não escorregarem pela água.
  constexpr float step = 0.09F;
  data.center = std::round(scene.view.toward.x / step) * step;
  constexpr float radius = 32;
  data.sun = sunView(scene, radius, waterShadowSize);
  input.water = {.data = data, .wakes = {}, .buffers = buffers_};
  addWakes(scene, *input.water);
}

}  // namespace adam
