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
#include "base/math.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"
#include "estado/swell.hpp"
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
constexpr float columnStep = 0.09F;

std::vector<float> columnPlaces() {
  // No meio, colunas pela metade: os dedos da borda do lábio têm um palmo, e a câmera passa rente a eles.
  constexpr std::size_t fine = 240;
  std::vector<float> half;
  half.reserve(fine * 3);
  for (std::size_t i = 0; i < fine; ++i) half.push_back(static_cast<float>(i) * columnStep / 2);
  const float edge = static_cast<float>(fine) * columnStep / 2;
  for (const float at : spread(160, columnStep, 1.045F, horizon - edge)) half.push_back(edge + at);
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
  auto& [left, back, right, front] = water.wakeArea;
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
}

// A espessura de uma folha dobrada: na ponta dela, um raio reto para dentro a percorreria inteira.
double sheet(const std::vector<Sample>& line, const Sample& from, double nx, double ny) {
  double least = farthest;
  for (int d = -3; d <= 3; ++d) {
    const double angle = d * 0.4;
    const double dx = (-nx * std::cos(angle)) + (ny * std::sin(angle));
    const double dy = (-ny * std::cos(angle)) - (nx * std::sin(angle));
    least = std::min(least, reach(line, from, dx, dy).value_or(farthest));
  }
  return least;
}

// A ponta do lábio: onde o corte para de avançar e volta. O segundo número é quanto ela já pende sobre a
// parede.
std::pair<std::size_t, double> lip(const std::vector<Sample>& line) {
  std::size_t tip = 0;
  double hangs = 0;
  double behind = line.back().across;
  for (std::size_t i = line.size() - 1; i-- > 1;) {
    behind = std::min(behind, line[i].across);
    const bool turns = line[i].across >= line[i - 1].across && line[i].across > line[i + 1].across;
    if (turns && line[i].across - behind > hangs) {
      tip = i;
      hangs = line[i].across - behind;
    }
  }
  return {tip, hangs};
}

double smooth(double from, double to, double value) {
  const double t = std::clamp((value - from) / (to - from), 0.0, 1.0);
  return t * t * (3 - (2 * t));
}

// Quanto cada ponto faz parte da borda que se desfia, e nela a espessura da folha.
void markLip(const std::vector<Sample>& line, std::vector<WaveTraits::Point>& row) {
  const auto [tip, hangs] = lip(line);
  const double falling = smooth(0.15, 1.5, hangs) * smooth(0.4, 1.8, line[tip].height);
  if (falling <= 0) return;
  for (std::size_t i = 0; i < row.size(); ++i) {
    const double far = (row[i].along - row[tip].along) / 0.55;
    const double near = std::exp(-far * far);
    if (near < 0.01) continue;
    const Sample& s = line[i];
    const double size = std::max(std::hypot(s.acrossByU, s.heightByU), 1e-9);
    const double thin = sheet(line, s, -s.heightByU / size, s.acrossByU / size);
    row[i].thickness = static_cast<float>(std::lerp(static_cast<double>(row[i].thickness), thin, near));
    row[i].lip = static_cast<float>(near * falling);
  }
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
          .along = static_cast<float>(along),
          .lip = 0};
    }
    markLip(line, row);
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
  mesh.shape_ = shape;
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

Result<void> WaterMesh::release(Gpu& gpu) const {
  for (const BufferId buffer : {buffers_.net, buffers_.traits, buffers_.us, buffers_.xs, buffers_.indices}) {
    if (auto done = gpu.release(buffer); !done) return done;
  }
  return {};
}

namespace {

// Quanto uma onda tapa, de perto, a linha da câmera até o que ela olha: 1 se a cruza, 0 se passa longe dela.
float barredBy(const std::vector<Wave>& sea, const View& view) {
  if (view.lens <= 0) return 0;
  const float far = length(view.toward - view.eye);
  const Vec3 ahead = normalized(view.toward - view.eye);
  constexpr float pace = 0.2F;
  constexpr int most = 30;
  float least = 1;
  for (int i = 1; i <= most && static_cast<float>(i) * pace < far * 0.72F; ++i) {
    const Vec3 at = view.eye + ahead * (static_cast<float>(i) * pace);
    for (const Wave& wave : sea) {
      const Vec3 there = wave.toSea(at);
      if (there.z < wave.low || there.z >= wave.high) continue;
      least = std::min(least, length(wavePoint(wave, waveNear(wave, at, std::nullopt), there.x).at - at));
    }
  }
  // O lábio desenhado, com a espuma, desce até 1 m além do que esta conta sabe.
  const float part = std::clamp((0.95F - least) / 0.3F, 0.0F, 1.0F);
  return part * part * (3 - (2 * part));
}

WaterData dataOf(WaterData data, const Wave& wave, const Sea& sea, float center, const ShadowViewData& sun) {
  data.at = wave.at;
  data.age = sea.age;
  data.peel = sea.peel;
  data.travel = sea.travel;
  data.ragged = sea.ragged;
  data.swellCount = static_cast<std::uint32_t>(wave.swells.count);
  for (std::size_t i = 0; i < wave.swells.count; ++i) {
    const Swells::One& one = wave.swells.list.at(i);
    data.swells.at(i) = {static_cast<float>(one.x), static_cast<float>(one.z),
                         static_cast<float>(std::fmod(-one.pace * wave.swells.seconds, 2 * std::numbers::pi)),
                         static_cast<float>(one.height)};
  }
  data.aging = sea.aging;
  data.clarity = sea.clarity;
  data.seabed = sea.seabed;
  data.size = sea.size;
  data.deep = sea.deep;
  data.shallow = sea.shallow;
  data.center = center;
  data.sun = sun;
  data.low = static_cast<float>(wave.low);
  data.high = static_cast<float>(wave.high);
  data.facing = static_cast<float>(wave.facing);
  data.aside = static_cast<float>(wave.aside);
  return data;
}

}  // namespace

Result<void> WaterMesh::place(const Scene& scene, FrameInput& input) const {
  std::vector<Wave> waves;
  for (const Sea& sea : scene.seas) {
    Wave wave{.shape = &shape_,
              .age = sea.age,
              .peel = sea.peel,
              .size = sea.size,
              .facing = cos(sea.turn),
              .aside = sin(sea.turn),
              .travel = sea.travel,
              .aging = sea.aging,
              .id = sea.id,
              .ragged = sea.ragged,
              .swells = scene.swells};
    wave.swells.seconds = std::fmod(scene.seconds, 3600);
    wave.at = wave.toSea(sea.at);
    waves.push_back(wave);
  }
  const auto placed = arrange(std::move(waves));
  if (!placed) return std::unexpected(placed.error());
  const Wave& first = placed->front();
  // Anda aos saltos do tamanho de uma coluna, para os vértices não escorregarem pela água.
  const float center = std::round(first.toSea(scene.view.toward).x / columnStep) * columnStep;
  constexpr float radius = 32;
  const ShadowViewData sun = sunView(scene, radius, waterShadowSize);
  WaterInput water;
  water.buffers = buffers_;
  input.frame.subject = length(scene.view.toward - scene.view.eye);
  input.frame.barred = barredBy(*placed, scene.view);
  for (const Wave& wave : *placed) {
    const Sea& sea = *std::ranges::find(scene.seas, wave.id, &Sea::id);
    const WaterData data = dataOf(data_, wave, sea, center, sun);
    water.waves.push_back(data);
    water.ids.push_back(wave.id);
  }
  water.sea = *placed;
  const Sea& calm = scene.seas.front();
  input.ponds.push_back({.at = {scene.view.toward.x, calm.at.y, scene.view.toward.z},
                         .clear = calm.clarity,
                         .right = {1, 0, 0},
                         .waves = 0.12F,
                         .up = {0, 1, 0},
                         .waveSize = 3,
                         .forward = {0, 0, 1},
                         .half = {horizon, calm.seabed, horizon},
                         .color = calm.shallow,
                         .time = input.frame.time});
  addWakes(scene, water);
  for (const Hull& hull : scene.hulls) {
    water.hulls.push_back({.at = hull.at,
                           .halfLong = hull.length / 2,
                           .along = hull.along,
                           .halfWide = hull.width / 2,
                           .up = hull.up,
                           .deep = hull.deep,
                           .side = cross(hull.along, hull.up),
                           .froth = hull.froth});
  }
  input.water = std::move(water);
  return {};
}

void alignWaves(const WaterInput& now, WaterInput& past) {
  std::vector<WaterData> waves;
  for (std::size_t i = 0; i < now.ids.size(); ++i) {
    const auto found = std::ranges::find(past.ids, now.ids[i]);
    waves.push_back(found != past.ids.end() ? past.waves[static_cast<std::size_t>(found - past.ids.begin())]
                                            : now.waves[i]);
  }
  past.waves = std::move(waves);
  past.ids = now.ids;
}

}  // namespace adam
