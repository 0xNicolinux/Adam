#include "estado/wave.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <optional>
#include <stdexcept>
#include <vector>

#include "base/error.hpp"
#include "estado/schema.hpp"
#include "estado/world.hpp"

namespace adam {
namespace {

using Weights = std::array<double, 4>;

// Quanto cada um dos quatro pontos vizinhos pesa, e como isso muda.
struct Spline {
  std::int64_t first;
  Weights value, slope;
};

Spline spline(double at, std::uint32_t count) {
  const double base = std::clamp(std::floor(at), 0.0, static_cast<double>(count - 1));
  const double t = std::clamp(at - base, 0.0, 1.0);
  const double s = 1 - t;
  return {.first = static_cast<std::int64_t>(base) - 1,
          .value = {s * s * s / 6, ((3 * t * t * t) - (6 * t * t) + 4) / 6,
                    ((-3 * t * t * t) + (3 * t * t) + (3 * t) + 1) / 6, t * t * t / 6},
          .slope = {-s * s / 2, ((3 * t * t) - (4 * t)) / 2, ((-3 * t * t) + (2 * t) + 1) / 2, t * t / 2}};
}

std::uint32_t inside(std::int64_t index, std::uint32_t count) {
  return static_cast<std::uint32_t>(std::clamp<std::int64_t>(index, 0, count - 1));
}

constexpr int cuts = 12;  // pedaços por ponto, ao percorrer o corte

}  // namespace

Result<WaveShape> WaveShape::build(const std::vector<std::vector<Vec3>>& ages) {
  constexpr std::size_t most = 64;
  if (ages.size() < 2 || ages.size() > most) {
    return std::unexpected(Error{std::format("a onda tem de 2 a {} idades; recebeu {}", most, ages.size())});
  }
  WaveShape shape;
  shape.ages_ = static_cast<std::uint32_t>(ages.size());
  shape.points_ = static_cast<std::uint32_t>(ages.front().size());
  if (shape.points_ < 4 || shape.points_ > most) {
    return std::unexpected(
        Error{std::format("cada idade tem de 4 a {} pontos; recebeu {}", most, shape.points_)});
  }
  for (std::size_t i = 0; i < ages.size(); ++i) {
    const std::vector<Vec3>& row = ages[i];
    if (row.size() != shape.points_) {
      return std::unexpected(
          Error{std::format("a idade {} tem {} pontos, e a primeira tem {}", i, row.size(), shape.points_)});
    }
    for (const Vec3 point : row) {
      const auto fits = [](float v) { return v >= -1000 && v <= 1000; };
      if (!fits(point.x) || !fits(point.y) || !(point.z >= 0 && point.z <= 1)) {
        return std::unexpected(
            Error{std::format("idade {}: um ponto é (distância, altura, espuma de 0 a 1), em metros", i)});
      }
      shape.net_.push_back(point);
    }
    if (row.front().y != 0 || row.back().y != 0 || row.front().x >= row.back().x) {
      return std::unexpected(Error{std::format(
          "idade {}: vá do mar aberto até a praia, com a primeira e a última altura em zero", i)});
    }
  }
  return shape;
}

WaveShape::Sample WaveShape::sample(double u, double age) const {
  const double last = points_ - 1;
  const double within = std::clamp(u, 0.0, last);
  const Spline along = spline(within, points_);
  const Spline aging = spline(std::clamp(age, 0.0, static_cast<double>(ages_ - 1)), ages_);
  Sample out;
  for (std::size_t j = 0; j < 4; ++j) {
    const std::size_t row = std::size_t{inside(aging.first + static_cast<std::int64_t>(j), ages_)} * points_;
    for (std::size_t i = 0; i < 4; ++i) {
      const Vec3 p = net_[row + inside(along.first + static_cast<std::int64_t>(i), points_)];
      const double both = along.value[i] * aging.value[j];
      out.across += both * p.x;
      out.height += both * p.y;
      out.foam += both * p.z;
      out.acrossByU += along.slope[i] * aging.value[j] * p.x;
      out.heightByU += along.slope[i] * aging.value[j] * p.y;
      out.acrossByAge += along.value[i] * aging.slope[j] * p.x;
      out.heightByAge += along.value[i] * aging.slope[j] * p.y;
    }
  }
  // Fora das pontas o mar é plano e u anda um metro por unidade.
  if (u != within) {
    out.across += u - within;
    out.acrossByU = 1;
    out.heightByU = 0;
  }
  if (age <= 0 || age >= ages_ - 1) out.acrossByAge = out.heightByAge = 0;
  return out;
}

double WaveShape::skin(double u, double age) const {
  const double last = points_ - 1;
  const double within = std::clamp(u, 0.0, last);
  const std::uint32_t pieces = (points_ - 1) * skinCuts;
  const auto first = std::min(static_cast<std::uint32_t>(within * skinCuts), pieces - 1);
  Sample after = sample(last, age);
  double along = after.across;
  double piece = 0;
  for (std::uint32_t i = pieces; i-- > first;) {
    const Sample before = sample(static_cast<double>(i) / skinCuts, age);
    piece = std::sqrt(((after.across - before.across) * (after.across - before.across)) +
                      ((after.height - before.height) * (after.height - before.height)));
    along -= piece;
    after = before;
  }
  return along + (piece * ((within * skinCuts) - first)) + (u - within);
}

Wave readWave(const World& world, const WaveShape& shape, EntityId id) {
  const Schema& schema = world.schema();
  const auto at = schema.field("at");
  const auto age = schema.field("waveAge");
  const auto peel = schema.field("peel");
  if (!at || !age || !peel) throw std::logic_error("faltam os componentes da onda");
  return {.shape = &shape,
          .at = world.read<Vec3>(id, *at),
          .age = world.read<double>(id, *age),
          .peel = world.read<double>(id, *peel)};
}

WavePoint wavePoint(const Wave& wave, double u, double x) {
  const WaveShape::Sample s = wave.shape->sample(u, wave.ageAt(x));
  // Produto dos dois sentidos da superfície: ao longo do corte e ao longo da crista.
  const double alongY = -wave.peel * s.heightByAge;
  const double alongZ = -wave.peel * s.acrossByAge;
  const double nx = (s.heightByU * alongZ) - (s.acrossByU * alongY);
  const double ny = s.acrossByU;
  const double nz = -s.heightByU;
  const double size = std::max(std::sqrt((nx * nx) + (ny * ny) + (nz * nz)), 1e-9);
  return {
      .at = {static_cast<float>(x), static_cast<float>(wave.at.y + s.height),
             static_cast<float>(wave.at.z + s.across)},
      .normal = {static_cast<float>(nx / size), static_cast<float>(ny / size), static_cast<float>(nz / size)},
      .foam = s.foam,
      .skin = wave.at.z + wave.shape->skin(u, wave.ageAt(x))};
}

double waveNear(const Wave& wave, Vec3 point, std::optional<double> hint) {
  const double age = wave.ageAt(point.x);
  const double z = static_cast<double>(point.z) - wave.at.z;
  const double y = static_cast<double>(point.y) - wave.at.y;
  const auto far = [&](double u) {
    const WaveShape::Sample s = wave.shape->sample(u, age);
    return ((s.across - z) * (s.across - z)) + ((s.height - y) * (s.height - y));
  };
  const double last = wave.shape->points() - 1;
  // No plano, fora do corte, a resposta é direta.
  const double start = wave.shape->sample(0, age).across;
  const double end = wave.shape->sample(last, age).across;
  if (z < start) return z - start;
  if (z > end) return last + z - end;
  constexpr double around = 1.5;
  const double low = hint ? std::clamp(*hint - around, 0.0, last) : 0;
  const double high = hint ? std::clamp(*hint + around, 0.0, last) : last;
  const int steps = std::max(1, static_cast<int>(std::ceil((high - low) * cuts)));
  const double step = (high - low) / steps;
  double best = low;
  double least = far(low);
  for (int i = 1; i <= steps; ++i) {
    const double u = low + (step * i);
    const double d = far(u);
    if (d < least) {
      least = d;
      best = u;
    }
  }
  double from = std::max(best - step, low);
  double to = std::min(best + step, high);
  for (int i = 0; i < 40; ++i) {
    const double third = (to - from) / 3;
    if (far(from + third) < far(to - third)) {
      to -= third;
    } else {
      from += third;
    }
  }
  return (from + to) / 2;
}

std::optional<double> waveOver(const Wave& wave, Vec3 point) {
  const double age = wave.ageAt(point.x);
  const double z = static_cast<double>(point.z) - wave.at.z;
  const double y = static_cast<double>(point.y) - wave.at.y;
  const int steps = static_cast<int>(wave.shape->points() - 1) * cuts;
  std::optional<double> least;
  WaveShape::Sample before = wave.shape->sample(0, age);
  for (int i = 1; i <= steps; ++i) {
    const WaveShape::Sample next = wave.shape->sample(static_cast<double>(i) / cuts, age);
    // A água de baixo do lábio anda para trás, em direção ao mar.
    if (before.across >= z && next.across < z) {
      const double part = (before.across - z) / (before.across - next.across);
      const double room = before.height + ((next.height - before.height) * part) - y;
      if (room > 0 && (!least || room < *least)) least = room;
    }
    before = next;
  }
  return least;
}

}  // namespace adam
