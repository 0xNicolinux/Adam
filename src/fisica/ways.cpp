#include "fisica/ways.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <numbers>
#include <optional>
#include <queue>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

#include "base/math.hpp"
#include "estado/probe.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"
#include "fisica/floors.hpp"

namespace adam {
namespace {

// Depois de olhar tantos lugares, fica com o melhor que achou.
constexpr std::size_t mostPlaces = 16'000;
constexpr float none = std::numeric_limits<float>::infinity();
constexpr float leapMargin = 0.2F;  // quanto o salto passa da altura de que precisa

// Um lugar em que se pode estar: um dos trechos de uma coluna. Para quem voa, a coluna inteira.
struct Spot {
  int column = 0, row = 0;
  std::uint32_t block = 0;  // qual, entre os da coluna
  float floor = 0;
  auto operator<=>(const Spot&) const = default;
};

struct Note {
  float cost = none;
  Spot from;
  float leap = 0;
  std::uint16_t ferry = 0;  // chegou por esta plataforma; 0 = nenhuma
  bool falls = false, closed = false;
  std::int8_t open = -1;  // se o corpo cabe aqui: -1, ainda não olhou
};

struct Step {
  int column = 0, row = 0;
};
constexpr std::array<Step, 8> around8 = {
    {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1}}};

class Search {
 public:
  Search(Floors& floors, const Errand& errand, std::uint64_t ignores) : floors_(floors), errand_(errand) {
    kind_.cell = std::clamp(errand.radius / 2, 0.1F, 0.5F);
    kind_.cosSlope = static_cast<float>(cos(errand.slope * std::numbers::pi / 180));
    kind_.ignores = ignores;
    kind_.sideways = errand.floats;
    // Entre colunas vizinhas, uma rampa sobe mais que o degrau.
    const float sine = std::sqrt(1 - (kind_.cosSlope * kind_.cosSlope));
    rise_ = errand.stepUp + (kind_.cell * sine / std::max(kind_.cosSlope, 0.1F));
    const int reach = static_cast<int>(std::ceil(errand.radius / kind_.cell)) + 1;
    for (int row = -reach; row <= reach; ++row) {
      for (int column = -reach; column <= reach; ++column) {
        if (oneRow() && row != 0) continue;
        const auto gap = [&](int cells) {
          return std::max(static_cast<float>(std::abs(cells)) - 0.5F, 0.0F) * kind_.cell;
        };
        const float far = std::sqrt((gap(column) * gap(column)) + (gap(row) * gap(row)));
        // Um quarto de coluna de tolerância: a parede quase nunca enche a dela.
        if (far < errand.radius - (kind_.cell * 0.25F)) disc_.push_back({column, row});
      }
    }
    topSpeed_ = std::sqrt(2 * errand.gravity * std::max(errand.jump, 0.0F));
  }

  Route run() {
    auto goal = nearest(errand_.to);
    // Um ponto dito a olho pode ter ficado um pouco abaixo do terreno.
    if (!goal) goal = nearest(errand_.to + Vec3{0, 2, 0});
    // Sem chão no destino, ele vai o mais perto que der.
    goal_ = goal
                ? *goal
                : Spot{.column = kind_.column(errand_.to.x), .row = rowOf(errand_.to), .floor = errand_.to.y};
    findShores();
    const auto start = begin();
    if (!start) return {};
    // Quase sempre dá para ir reto, e aí não há o que procurar.
    if (goal && *start != *goal && note(*start).ferry == 0 && seesOnFoot(*start, *goal)) {
      Route way{.stops = {{.at = placeOf(*goal)}}, .whole = true};
      settle(way);
      return way;
    }
    const Spot best = walk(*start);
    Route way = traceBack(best);
    way.whole = goal && best == *goal;
    if (way.whole && !way.stops.empty() && way.stops.back().leap == 0) settle(way);
    return way;
  }

 private:
  // Termina no ponto pedido, e não no meio da coluna dele.
  void settle(Route& way) const {
    Vec3& last = way.stops.back().at;
    last = errand_.floats ? errand_.to : Vec3{errand_.to.x, last.y, errand_.to.z};
    if (errand_.flat) last.z = errand_.from.z;
  }

  struct Visited {
    const FloorTile* tile = nullptr;
    std::vector<Note> notes;
  };

  [[nodiscard]] bool oneRow() const { return errand_.flat && !errand_.floats; }
  [[nodiscard]] int rowOf(Vec3 at) const { return kind_.column(errand_.floats ? at.y : at.z); }

  Visited& visited(int column, int row) {
    const auto down = [](int cell) {
      return cell >= 0 ? cell / FloorTile::side : ((cell + 1) / FloorTile::side) - 1;
    };
    const std::pair key(down(column), down(row));
    if (lastKey_ == key && last_ != nullptr) return *last_;
    Visited& found = tiles_[key];
    if (found.tile == nullptr) {
      found.tile = &floors_.tile(kind_, key.first, key.second);
      found.notes.resize(errand_.floats ? std::size_t{FloorTile::side} * FloorTile::side
                                        : found.tile->size());
    }
    lastKey_ = key;
    last_ = &found;
    return found;
  }
  static int inTile(int cell) { return ((cell % FloorTile::side) + FloorTile::side) % FloorTile::side; }

  std::span<const Slab> blocksAt(int column, int row) {
    return visited(column, row).tile->at(inTile(column), inTile(row));
  }
  Note& note(const Spot& spot) {
    Visited& in = visited(spot.column, spot.row);
    const int column = inTile(spot.column);
    const int row = inTile(spot.row);
    if (errand_.floats)
      return in.notes[(static_cast<std::size_t>(row) * FloorTile::side) + static_cast<std::size_t>(column)];
    return in.notes[in.tile->first(column, row) + spot.block];
  }

  // Nada cheio entre estas alturas, na largura do corpo. Lajes só contam se thin.
  bool isClear(int column, int row, float low, float high, bool thin) {
    return std::ranges::all_of(disc_, [&](Step off) {
      return std::ranges::none_of(blocksAt(column + off.column, row + off.row), [&](const Slab& block) {
        return block.high > low && block.low < high && (thin || !block.thin);
      });
    });
  }

  // O corpo cabe de pé aqui?
  bool fits(const Spot& spot) {
    Note& known = note(spot);
    if (known.open < 0) {
      const bool open = errand_.floats ? isClear(spot.column, spot.row, errand_.from.z - errand_.radius,
                                                 errand_.from.z + errand_.radius, true)
                                       : hasRoom(spot);
      note(spot).open = open ? 1 : 0;
    }
    return note(spot).open == 1;
  }
  bool hasRoom(const Spot& spot) {
    return std::ranges::all_of(disc_, [&](Step off) {
      // Em uma rampa, o chão ao lado é mais alto sem ser parede.
      const float far = static_cast<float>(std::max(std::abs(off.column), std::abs(off.row)));
      const float high = spot.floor + errand_.height;
      return std::ranges::none_of(
          blocksAt(spot.column + off.column, spot.row + off.row), [&](const Slab& block) {
            return !block.thin && block.low < high && block.high > spot.floor + riseTo(spot, block, far);
          });
    });
  }

  // O chão desta coluna mais alto até high, e não abaixo de low.
  std::optional<Spot> floorIn(int column, int row, float low, float high) {
    if (errand_.floats) {
      const Spot spot{.column = column, .row = row};
      return fits(spot) ? std::optional(spot) : std::nullopt;
    }
    const auto blocks = blocksAt(column, row);
    for (std::size_t i = blocks.size(); i-- > 0;) {
      const Slab block = blocks[i];
      if (block.high > high) continue;
      if (block.high < low) return std::nullopt;
      const Spot spot{
          .column = column, .row = row, .block = static_cast<std::uint32_t>(i), .floor = block.high};
      if (block.stands && fits(spot)) return spot;
      if (!block.thin) return std::nullopt;
    }
    return std::nullopt;
  }

  // O lugar livre mais perto de um ponto, que pode estar no meio do corpo de alguém ou encostado na parede.
  std::optional<Spot> nearest(Vec3 at) {
    const int column = kind_.column(at.x);
    const int row = rowOf(at);
    std::optional<Spot> best;
    int bestFar = std::numeric_limits<int>::max();
    for (int dz = -4; dz <= 4; ++dz) {
      for (int dx = -4; dx <= 4; ++dx) {
        const int far = (dx * dx) + (dz * dz);
        if (far >= bestFar || (oneRow() && dz != 0)) continue;
        if (const auto spot = floorIn(column + dx, row + dz, at.y - 50, at.y + 0.05F)) {
          best = spot;
          bestFar = far;
        }
      }
    }
    return best;
  }

  [[nodiscard]] float guess(const Spot& spot) const {
    const auto dx = static_cast<float>(std::abs(spot.column - goal_.column));
    const auto dz = static_cast<float>(std::abs(spot.row - goal_.row));
    const float flat = std::max(dx, dz) + (0.41421F * std::min(dx, dz));
    return std::max(flat * kind_.cell, std::abs(spot.floor - goal_.floor) * 0.5F);
  }

  // Uma ponta de uma plataforma.
  struct Gate {
    std::size_t ferry = 0;
    bool far = false;
  };

  // De que lugares se passa para cada plataforma, em cada ponta: os do chão em volta dela, na mesma altura.
  void findShores() {
    if (errand_.floats) return;
    shores_.resize(errand_.ferries.size() * 2);
    for (std::size_t i = 0; i < shores_.size(); ++i) {
      const Crossing& ferry = errand_.ferries[i / 2];
      const Vec3 top = i % 2 == 0 ? ferry.from : ferry.to;
      const Vec3 half = ferry.size * 0.5F;
      const float ring = errand_.radius + 0.35F;
      const int lastRow = oneRow() ? rowOf(errand_.from) : kind_.column(top.z + half.z + ring);
      const int lastColumn = kind_.column(top.x + half.x + ring);
      for (int row = oneRow() ? lastRow : kind_.column(top.z - half.z - ring); row <= lastRow; ++row) {
        for (int column = kind_.column(top.x - half.x - ring); column <= lastColumn; ++column) {
          const auto spot = floorIn(column, row, top.y - errand_.stepUp, top.y + errand_.stepUp);
          if (!spot) continue;
          const Vec3 off = placeOf(*spot) - top;
          if (std::abs(off.x) < half.x && std::abs(off.z) < half.z) continue;  // embaixo dela
          shores_[i].push_back(*spot);
          gates_.emplace(*spot, Gate{.ferry = i / 2, .far = i % 2 == 1});
        }
      }
    }
    boarded_.resize(shores_.size());
  }

  // Chegou à beira de uma plataforma: dela, desce-se em qualquer lugar da outra ponta.
  void board(const Spot& here) {
    const auto [first, last] = gates_.equal_range(here);
    for (auto it = first; it != last; ++it) {
      const Gate gate = it->second;
      const std::size_t end = (gate.ferry * 2) + (gate.far ? 1 : 0);
      // Quem chega primeiro à beira já chega pelo lado mais curto.
      if (boarded_[end]) continue;
      boarded_[end] = true;
      const Crossing& ferry = errand_.ferries[gate.ferry];
      const float seconds = (length(ferry.to - ferry.from) / ferry.speed) + ferry.rest + 1;
      for (const Spot& land : shores_[end ^ 1U]) {
        const float across = length(placeOf(land) - (gate.far ? ferry.from : ferry.to));
        reach(here, land, (seconds * errand_.pace) + across, 0, false, gate.ferry + 1);
      }
    }
  }

  // Onde a busca começa. Quem já está em uma plataforma pode descer em qualquer das pontas.
  std::optional<Spot> begin() {
    const auto on = std::ranges::find(errand_.ferries, errand_.aboard, &Crossing::ferry);
    if (errand_.aboard == EntityId{} || on == errand_.ferries.end()) {
      const auto start = nearest(errand_.from);
      if (start) enter(*start, 0, 0);
      return start;
    }
    const auto i = static_cast<std::size_t>(on - errand_.ferries.begin());
    std::optional<Spot> start;
    for (const std::size_t end : {i * 2, (i * 2) + 1}) {
      for (const Spot& land : shores_[end]) {
        enter(land, length(placeOf(land) - errand_.from), i + 1);
        start = land;
      }
    }
    return start;
  }
  void enter(const Spot& spot, float cost, std::size_t ferry) {
    Note& known = note(spot);
    if (known.cost <= cost) return;
    known.cost = cost;
    known.from = spot;
    known.ferry = static_cast<std::uint16_t>(ferry);
    push(spot, cost);
  }

  // Devolve o destino, ou o lugar mais perto dele.
  Spot walk(const Spot& start) {
    Spot best = start;
    float bestGuess = none;
    std::size_t places = 0;
    while (!queue_.empty() && places < mostPlaces) {
      const Spot here = std::get<2>(queue_.top());
      queue_.pop();
      Note& known = note(here);
      if (known.closed) continue;
      known.closed = true;
      ++places;
      if (const float left = guess(here); left < bestGuess) {
        best = here;
        bestGuess = left;
      }
      if (here == goal_) return here;
      for (std::size_t i = 0; i < around8.size(); ++i) {
        if (oneRow() && around8[i].row != 0) continue;
        const auto next = stepTo(here, around8[i]);
        if (next) reach(here, *next, kind_.cell * (i < 4 ? 1.0F : 1.41421F), 0, false);
        if (!errand_.floats) leave(here, around8[i], next.has_value());
      }
      if (errand_.jump > 0) climb(here);
      if (!gates_.empty()) board(here);
    }
    return best;
  }

  void push(const Spot& spot, float cost) {
    // O número de ordem desempata: o caminho não depende de como a fila se arruma por dentro.
    queue_.emplace(-(cost + guess(spot)), -static_cast<std::int64_t>(++pushed_), spot);
  }

  void reach(const Spot& from, const Spot& to, float price, float leap, bool falls, std::size_t ferry = 0) {
    const float cost = note(from).cost + price;
    Note& known = note(to);
    if (known.closed || cost >= known.cost - 1e-4F) return;
    known.cost = cost;
    known.from = from;
    known.leap = leap;
    known.falls = falls;
    known.ferry = static_cast<std::uint16_t>(ferry);
    push(to, cost);
  }

  const Slab& slabOf(const Spot& spot) { return blocksAt(spot.column, spot.row)[spot.block]; }
  // Quanto se pode subir daqui até um trecho a tantas colunas. Mais que o degrau, só em uma rampa: pela
  // beirada dela, ou em uma caixa, o corpo para.
  float riseTo(const Spot& here, const Slab& next, float cells) {
    const float steep = std::max(slabOf(here).steep, next.steep);
    return std::max(errand_.stepUp, steep * kind_.cell * cells * 1.5F) + 0.01F;
  }

  // O vizinho a que se chega andando.
  std::optional<Spot> stepTo(const Spot& here, Step way) {
    const auto near = [&](int column, int row) {
      const auto spot = floorIn(here.column + column, here.row + row, here.floor - rise_, here.floor + rise_);
      if (!spot || errand_.floats) return spot;
      return spot->floor - here.floor <= riseTo(here, slabOf(*spot), 1) ? spot : std::nullopt;
    };
    // Na diagonal, os dois lados também precisam estar livres.
    if (way.column != 0 && way.row != 0 && (!near(way.column, 0) || !near(0, way.row))) return std::nullopt;
    return near(way.column, way.row);
  }

  // Com que velocidade saltar para ir tão longe e subir tanto. Vazio se não dá.
  [[nodiscard]] std::optional<float> leapFor(float far, float up) const {
    const float g = errand_.gravity;
    float speed = std::sqrt(2 * g * std::max(up + leapMargin, 0.15F));
    const auto flight = [&](float v) { return (v + std::sqrt(std::max((v * v) - (2 * g * up), 0.0F))) / g; };
    // Mais alto, ele fica mais tempo no ar e chega mais longe.
    while (speed <= topSpeed_ && flight(speed) * errand_.pace * 0.9F < far) speed += 0.25F;
    return speed <= topSpeed_ + 1e-3F ? std::optional(speed) : std::nullopt;
  }

  // Sai do chão nesta direção: salta um vão ou para um lugar mais alto, ou se deixa cair.
  void leave(const Spot& here, Step way, bool canWalk) {
    const bool jumps = errand_.jump > 0;
    if (!jumps && (canWalk || errand_.drop <= 0)) return;
    const float stride = kind_.cell * (way.column != 0 && way.row != 0 ? 1.41421F : 1.0F);
    const float flight = 2 * topSpeed_ / errand_.gravity;
    const float farthest = jumps ? std::max(flight * errand_.pace, errand_.radius * 3) : errand_.radius * 3;
    const float low = here.floor - std::max(errand_.drop, errand_.stepUp);
    const float high = here.floor + (jumps ? errand_.jump - leapMargin : 0);
    for (int k = 1; static_cast<float>(k) * stride <= farthest; ++k) {
      const int column = here.column + (way.column * k);
      const int row = here.row + (way.row * k);
      // Uma parede mais alta que o salto encerra a direção.
      if (!isOpenAbove(column, row, high)) return;
      const auto land = landing(column, row, low, high, here, canWalk);
      if (!land) continue;
      const float far = static_cast<float>(k) * stride;
      const float up = land->floor - here.floor;
      if (up < -errand_.stepUp && far <= errand_.radius * 3 &&
          crosses(here, way, k, here.floor + 0.05F, *land)) {
        reach(here, *land, far + 0.5F, 0, true);
        return;
      }
      if (!jumps) continue;
      const auto speed = leapFor(far, up);
      if (!speed) continue;
      const float top = here.floor + (*speed * *speed / (2 * errand_.gravity));
      if (!crosses(here, way, k, std::max(here.floor, land->floor) + 0.05F, *land) ||
          !isClear(here.column, here.row, here.floor + errand_.stepUp, top + errand_.height, false))
        continue;
      reach(here, *land, far + 1 + (*speed / errand_.gravity), *speed, false);
      return;
    }
  }
  bool isOpenAbove(int column, int row, float high) {
    return std::ranges::none_of(blocksAt(column, row), [&](const Slab& block) {
      return !block.thin && block.low < high && block.high > high + errand_.height;
    });
  }
  // Onde se pousa nesta coluna. Se dá para ir andando nesta direção, só interessa o que está acima.
  std::optional<Spot> landing(int column, int row, float low, float high, const Spot& here, bool canWalk) {
    const float floor = here.floor;
    const auto blocks = blocksAt(column, row);
    for (std::size_t i = blocks.size(); i-- > 0;) {
      const Slab block = blocks[i];
      if (block.high > high || !block.stands) continue;
      if (block.high < (canWalk ? floor + errand_.stepUp : low)) return std::nullopt;
      const Spot spot{
          .column = column, .row = row, .block = static_cast<std::uint32_t>(i), .floor = block.high};
      if (canWalk && block.high - floor <= riseTo(here, block, 1)) return std::nullopt;
      if (fits(spot)) return spot;
    }
    return std::nullopt;
  }
  // O corpo passa por cima de tudo até lá, com os pés nesta altura, e desce livre no fim?
  bool crosses(const Spot& here, Step way, int cells, float feet, const Spot& land) {
    for (int k = 1; k <= cells; ++k) {
      if (!isClear(here.column + (way.column * k), here.row + (way.row * k), feet, feet + errand_.height,
                   false))
        return false;
    }
    return isClear(land.column, land.row, land.floor + errand_.stepUp, feet + errand_.height, false);
  }

  // Sobe reto, atravessando a laje que está em cima.
  void climb(const Spot& here) {
    const auto blocks = blocksAt(here.column, here.row);
    for (std::size_t i = here.block + 1; i < blocks.size(); ++i) {
      const Slab block = blocks[i];
      if (!block.thin || block.high > here.floor + errand_.jump - leapMargin) return;
      const Spot land{.column = here.column,
                      .row = here.row,
                      .block = static_cast<std::uint32_t>(i),
                      .floor = block.high};
      const auto speed = leapFor(0, land.floor - here.floor);
      if (!speed || !block.stands || !fits(land)) continue;
      if (!isClear(here.column, here.row, here.floor + errand_.stepUp, land.floor + errand_.height, false))
        return;
      reach(here, land, 1 + (*speed / errand_.gravity), *speed, false);
      return;
    }
  }

  [[nodiscard]] Vec3 placeOf(const Spot& spot) const {
    const float half = kind_.cell / 2;
    const float across = kind_.start(spot.column) + half;
    const float along = kind_.start(spot.row) + half;
    if (errand_.floats) return {across, along, errand_.from.z};
    return {across, spot.floor, errand_.flat ? errand_.from.z : along};
  }

  // Dá para ir reto de um ao outro, sempre pelo chão?
  bool seesOnFoot(const Spot& from, const Spot& to) {
    const int columns = to.column - from.column;
    const int rows = to.row - from.row;
    const int most = std::max(std::abs(columns), std::abs(rows));
    Spot here = from;
    for (int i = 1; i <= most; ++i) {
      const auto along = [&](int whole) {
        return static_cast<int>(std::lround(static_cast<double>(whole) * i / most));
      };
      const Step way{from.column + along(columns) - here.column, from.row + along(rows) - here.row};
      const auto next = stepTo(here, way);
      if (!next) return false;
      here = *next;
    }
    return here == to;
  }

  // Chegou aqui sem ser andando?
  static bool isCarried(const Note& note) { return note.leap > 0 || note.falls || note.ferry != 0; }
  Stop arrival(const Spot& spot) {
    const Note& known = note(spot);
    return {.at = placeOf(spot),
            .leap = known.leap,
            .falls = known.falls,
            .ferry = known.ferry == 0 ? EntityId{} : errand_.ferries[known.ferry - std::size_t{1}].ferry};
  }

  // Do fim ao começo, e depois só os cantos.
  Route traceBack(const Spot& end) {
    std::vector<Spot> spots;
    for (Spot at = end; note(at).from != at; at = note(at).from) spots.push_back(at);
    const Spot start = spots.empty() ? end : note(spots.back()).from;
    spots.push_back(start);
    std::ranges::reverse(spots);
    Route way;
    if (note(start).ferry != 0) way.stops.push_back(arrival(start));
    std::size_t anchor = 0;
    while (anchor + 1 < spots.size()) {
      if (isCarried(note(spots[anchor + 1]))) {
        way.stops.push_back(arrival(spots[anchor + 1]));
        ++anchor;
        continue;
      }
      std::size_t last = anchor + 1;
      while (last + 1 < spots.size() && !isCarried(note(spots[last + 1]))) ++last;
      // O mais longe a que se vai reto. A busca pela metade erra raramente, e só deixa um canto a mais.
      std::size_t good = anchor + 1;
      for (std::size_t step = last - good; step > 0; step /= 2) {
        while (good + step <= last && seesOnFoot(spots[anchor], spots[good + step])) good += step;
      }
      way.stops.push_back({.at = placeOf(spots[good])});
      anchor = good;
    }
    return way;
  }

  Floors& floors_;
  Errand errand_;
  FloorKind kind_;
  float rise_ = 0;          // quanto o chão pode subir de uma coluna para a vizinha
  float topSpeed_ = 0;      // a do salto mais alto
  std::vector<Step> disc_;  // as colunas que o corpo ocupa
  Spot goal_;
  std::vector<std::vector<Spot>> shores_;  // de cada plataforma, em volta de uma ponta e da outra
  std::multimap<Spot, Gate> gates_;
  std::vector<bool> boarded_;
  std::map<std::pair<int, int>, Visited> tiles_;
  std::pair<int, int> lastKey_;
  Visited* last_ = nullptr;
  std::priority_queue<std::tuple<float, std::int64_t, Spot>> queue_;
  std::uint64_t pushed_ = 0;
};

}  // namespace

Route findRoute(Floors& floors, const Errand& errand, std::uint64_t ignores) {
  floors.trim();
  return Search(floors, errand, ignores).run();
}

}  // namespace adam
