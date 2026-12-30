#include "fisica/flights.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <queue>
#include <span>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

#include "estado/probe.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"
#include "fisica/floors.hpp"

namespace adam {
namespace {

constexpr std::size_t mostPlaces = 6'000;
// Dar mais peso ao que falta acha um caminho quase tão curto olhando muito menos lugares.
constexpr float haste = 1.3F;

// Um cubo do ar, contado em lados dele.
struct Cube {
  int x = 0, y = 0, z = 0;
  auto operator<=>(const Cube&) const = default;
};
struct CubeHash {
  std::size_t operator()(const Cube& c) const {
    const auto part = [](int v) { return static_cast<std::uint64_t>(static_cast<std::uint32_t>(v)); };
    std::uint64_t h = part(c.x) * 0x9E3779B97F4A7C15ULL;
    h = (h ^ (h >> 29U) ^ part(c.y)) * 0xBF58476D1CE4E5B9ULL;
    h = (h ^ (h >> 32U) ^ part(c.z)) * 0x94D049BB133111EBULL;
    return h ^ (h >> 31U);
  }
};

struct Note {
  float cost = std::numeric_limits<float>::infinity();
  Cube from;
  bool looked = false, open = false, closed = false;
};

class Flight {
 public:
  Flight(Floors& floors, const Errand& errand, std::uint64_t ignores) : floors_(floors), errand_(errand) {
    kind_.cell = std::clamp(errand.radius / 2, 0.1F, 0.5F);
    kind_.ignores = ignores;
    side_ = kind_.cell * 2;
  }

  Route run() {
    const Vec3 from = errand_.from;
    const Vec3 to = errand_.to;
    const bool lands = isFree(to);
    if (lands && sees(from, to)) return {.stops = {{.at = to}}, .whole = true};
    const auto start = nearest(from);
    const auto goal = nearest(to);
    if (!start) return {};
    goal_ = goal.value_or(cubeAt(to));
    const Cube best = flyFrom(*start);
    Route way;
    way.whole = goal && best == goal_;
    std::vector<Vec3> points{from};
    for (const Cube& cube : traced(*start, best)) points.push_back(middle(cube));
    if (way.whole && lands) points.push_back(to);
    straighten(points, way);
    return way;
  }

 private:
  [[nodiscard]] Cube cubeAt(Vec3 at) const {
    const auto cell = [&](float v) { return static_cast<int>(std::floor(v / side_)); };
    return {cell(at.x), cell(at.y), cell(at.z)};
  }
  [[nodiscard]] Vec3 middle(const Cube& c) const {
    const auto at = [&](int v) { return (static_cast<float>(v) + 0.5F) * side_; };
    return {at(c.x), at(c.y), at(c.z)};
  }

  std::span<const Slab> blocksAt(int column, int row) {
    const auto down = [](int cell) {
      return cell >= 0 ? cell / FloorTile::side : ((cell + 1) / FloorTile::side) - 1;
    };
    const std::pair key(down(column), down(row));
    if (last_ == nullptr || key != lastKey_) {
      const FloorTile*& tile = tiles_[key];
      if (tile == nullptr) tile = &floors_.tile(kind_, key.first, key.second);
      last_ = tile;
      lastKey_ = key;
    }
    return last_->at(column - (key.first * FloorTile::side), row - (key.second * FloorTile::side));
  }

  // Uma bola do tamanho do corpo cabe aqui?
  bool isFree(Vec3 at) {
    const float radius = errand_.radius;
    const int lastRow = kind_.column(at.z + radius);
    const int lastColumn = kind_.column(at.x + radius);
    // Quanto da coluna falta para chegar ao meio da bola.
    const auto gap = [&](int cell, float middle) {
      const float start = kind_.start(cell);
      return std::max({start - middle, middle - start - kind_.cell, 0.0F});
    };
    for (int row = kind_.column(at.z - radius); row <= lastRow; ++row) {
      const float dz = gap(row, at.z);
      for (int column = kind_.column(at.x - radius); column <= lastColumn; ++column) {
        const float dx = gap(column, at.x);
        const float half = (radius * radius) - (dx * dx) - (dz * dz);
        if (half <= 0) continue;
        const float tall = std::sqrt(half);
        for (const Slab& block : blocksAt(column, row)) {
          if (block.high > at.y - tall && block.low < at.y + tall) return false;
        }
      }
    }
    return true;
  }

  // Voa reto de um ponto a outro? O primeiro não conta: ele já está lá.
  bool sees(Vec3 from, Vec3 to) {
    const Vec3 way = to - from;
    const int most = std::max(static_cast<int>(std::ceil(length(way) / kind_.cell)), 1);
    if (most > 2000) return false;
    for (int i = 1; i <= most; ++i) {
      if (!isFree(from + way * (static_cast<float>(i) / static_cast<float>(most)))) return false;
    }
    return true;
  }

  bool isOpen(const Cube& cube) {
    Note& known = notes_[cube];
    if (!known.looked) {
      known.looked = true;
      known.open = isFree(middle(cube));
    }
    return known.open;
  }

  // O cubo livre mais perto de um ponto, que pode estar encostado na parede.
  std::optional<Cube> nearest(Vec3 at) {
    const Cube home = cubeAt(at);
    std::optional<Cube> best;
    float bestFar = std::numeric_limits<float>::infinity();
    for (int y = -2; y <= 2; ++y) {
      for (int z = -2; z <= 2; ++z) {
        for (int x = -2; x <= 2; ++x) {
          const Cube cube{home.x + x, home.y + y, home.z + z};
          const float far = length(middle(cube) - at);
          if (far >= bestFar || !isOpen(cube)) continue;
          best = cube;
          bestFar = far;
        }
      }
    }
    return best;
  }

  [[nodiscard]] float guess(const Cube& cube) const { return length(middle(cube) - middle(goal_)); }

  // Devolve o destino, ou o lugar mais perto dele.
  Cube flyFrom(const Cube& start) {
    notes_[start].cost = 0;
    queue_.emplace(-guess(start) * haste, 0, start);
    Cube best = start;
    float bestGuess = guess(start);
    std::size_t places = 0;
    while (!queue_.empty() && places < mostPlaces) {
      const Cube here = std::get<2>(queue_.top());
      queue_.pop();
      Note& known = notes_[here];
      if (known.closed) continue;
      known.closed = true;
      const float cost = known.cost;
      ++places;
      if (const float left = guess(here); left < bestGuess) {
        best = here;
        bestGuess = left;
      }
      if (here == goal_) return here;
      for (int i = 0; i < 27; ++i) {
        const Cube way{(i % 3) - 1, ((i / 3) % 3) - 1, (i / 9) - 1};
        const int axes = std::abs(way.x) + std::abs(way.y) + std::abs(way.z);
        if (axes == 0) continue;
        reach(here, way, cost + (side_ * std::sqrt(static_cast<float>(axes))));
      }
    }
    return best;
  }

  void reach(const Cube& here, const Cube& way, float cost) {
    const Cube next{here.x + way.x, here.y + way.y, here.z + way.z};
    if (!isOpen(next)) return;
    // Na diagonal, não corta a quina.
    if (way.x != 0 && !isOpen({here.x + way.x, here.y, here.z})) return;
    if (way.y != 0 && !isOpen({here.x, here.y + way.y, here.z})) return;
    if (way.z != 0 && !isOpen({here.x, here.y, here.z + way.z})) return;
    Note& known = notes_[next];
    if (known.closed || cost >= known.cost - 1e-4F) return;
    known.cost = cost;
    known.from = here;
    // O número de ordem desempata: o caminho não depende de como a fila se arruma por dentro.
    queue_.emplace(-(cost + (guess(next) * haste)), -static_cast<std::int64_t>(++pushed_), next);
  }

  std::vector<Cube> traced(const Cube& start, const Cube& end) {
    std::vector<Cube> cubes;
    for (Cube at = end; at != start; at = notes_[at].from) cubes.push_back(at);
    cubes.push_back(start);
    std::ranges::reverse(cubes);
    return cubes;
  }

  // Só os cantos: de cada um, o mais longe a que se vai reto.
  void straighten(const std::vector<Vec3>& points, Route& way) {
    std::size_t anchor = 0;
    while (anchor + 1 < points.size()) {
      std::size_t good = anchor + 1;
      for (std::size_t step = points.size() - 1 - good; step > 0; step /= 2) {
        while (good + step < points.size() && sees(points[anchor], points[good + step])) good += step;
      }
      way.stops.push_back({.at = points[good]});
      anchor = good;
    }
  }

  Floors& floors_;
  Errand errand_;
  FloorKind kind_;
  float side_ = 0.4F;  // de um cubo
  Cube goal_;
  std::unordered_map<Cube, Note, CubeHash> notes_;
  std::map<std::pair<int, int>, const FloorTile*> tiles_;
  std::pair<int, int> lastKey_;
  const FloorTile* last_ = nullptr;
  std::priority_queue<std::tuple<float, std::int64_t, Cube>> queue_;
  std::uint64_t pushed_ = 0;
};

}  // namespace

Route findFlight(Floors& floors, const Errand& errand, std::uint64_t ignores) {
  floors.trim();
  return Flight(floors, errand, ignores).run();
}

}  // namespace adam
