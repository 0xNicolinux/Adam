#include "jogo/bores.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "estado/model.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"
#include "estado/terrain.hpp"
#include "jogo/relief.hpp"

namespace adam {
namespace {

constexpr std::string_view digits = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
constexpr std::int64_t base = static_cast<std::int64_t>(digits.size());
constexpr std::int64_t shift = 5'000'000;  // os pontos vão de -50 km a 50 km
constexpr int pointSize = 4;
constexpr char mark = '!';  // separa as alturas dos túneis

constexpr float rough = 0.16F;   // quanto a parede ondula, em relação ao raio
constexpr float floorAt = 0.6F;  // o piso, mais plano, fica a esta parte do raio abaixo do meio
constexpr float lip = 0.12F;     // o que a beirada da boca avança, para não sobrar fresta

void put(std::string& out, float metres) {
  std::int64_t value = std::clamp<std::int64_t>(std::llround(metres * 100) + shift, 0, (2 * shift) - 1);
  std::array<char, pointSize> text{};
  for (int i = pointSize - 1; i >= 0; --i, value /= base)
    text.at(static_cast<std::size_t>(i)) = digits[static_cast<std::size_t>(value % base)];
  out.append(text.data(), text.size());
}

std::optional<float> take(std::string_view& text) {
  if (text.size() < pointSize) return std::nullopt;
  std::int64_t value = 0;
  for (const char letter : text.substr(0, pointSize)) {
    const std::size_t digit = digits.find(letter);
    if (digit == std::string_view::npos) return std::nullopt;
    value = (value * base) + static_cast<std::int64_t>(digit);
  }
  text.remove_prefix(pointSize);
  if (value >= 2 * shift) return std::nullopt;
  return static_cast<float>(value - shift) / 100;
}

// Um número de 0 a 1 que só depende da casa.
float chance(int x, int y, int z) {
  auto n = (static_cast<std::uint32_t>(x) * 374761393U) + (static_cast<std::uint32_t>(y) * 668265263U) +
           (static_cast<std::uint32_t>(z) * 2147483647U);
  n = (n ^ (n >> 13U)) * 1274126177U;
  return static_cast<float>((n ^ (n >> 16U)) & 0xFFFFU) / 65535;
}

float blend(float a, float b, float t) { return a + ((b - a) * t); }

// Ondas suaves de -1 a 1, iguais em qualquer sistema.
float waves(Vec3 at) {
  const Vec3 low{std::floor(at.x), std::floor(at.y), std::floor(at.z)};
  const auto soft = [](float t) { return t * t * (3 - (2 * t)); };
  const Vec3 part{soft(at.x - low.x), soft(at.y - low.y), soft(at.z - low.z)};
  const auto corner = [&](int x, int y, int z) {
    return chance(static_cast<int>(low.x) + x, static_cast<int>(low.y) + y, static_cast<int>(low.z) + z);
  };
  const auto side = [&](int z) {
    return blend(blend(corner(0, 0, z), corner(1, 0, z), part.x),
                 blend(corner(0, 1, z), corner(1, 1, z), part.x), part.y);
  };
  return (blend(side(0), side(1), part.z) * 2) - 1;
}

// A que distância da parede do túnel: negativa dentro dele.
float away(const Bore& bore, Vec3 at) {
  const Vec3 line = bore.to - bore.from;
  const float whole = dot(line, line);
  const float t = whole > 0 ? std::clamp(dot(at - bore.from, line) / whole, 0.0F, 1.0F) : 0;
  const Vec3 middle = bore.from + line * t;
  const float round =
      length(at - middle) - bore.radius +
      (waves(at * (1.3F / bore.radius)) + (0.4F * waves(at * (3.1F / bore.radius)))) * rough * bore.radius;
  const float flat =
      middle.y - (bore.radius * floorAt) - at.y + (waves(at * (0.9F / bore.radius)) * 0.05F * bore.radius);
  return std::max(round, flat);
}

float away(std::span<const Bore> bores, Vec3 at) {
  float least = 1e9F;
  for (const Bore& bore : bores) least = std::min(least, away(bore, at));
  return least;
}

struct Box {
  Vec3 low, high;
};
Box boxOf(const Bore& bore) {
  const float far = bore.radius * (1 + (rough * 1.4F));
  const auto each = [&](auto join) {
    return Vec3{join(bore.from.x, bore.to.x), join(bore.from.y, bore.to.y), join(bore.from.z, bore.to.z)};
  };
  return {.low = each([](float a, float b) { return std::min(a, b); }) - Vec3{far, far, far},
          .high = each([](float a, float b) { return std::max(a, b); }) + Vec3{far, far, far}};
}

// Um vértice e de que lado do corte ele está: fica o que não é negativo.
struct Cut {
  Vertex vertex;
  float side = 0;
};

Cut between(const Cut& a, const Cut& b) {
  const float t = a.side / (a.side - b.side);
  Cut out{.vertex = a.vertex};
  out.vertex.at = a.vertex.at + (b.vertex.at - a.vertex.at) * t;
  out.vertex.normal = normalized(a.vertex.normal + (b.vertex.normal - a.vertex.normal) * t);
  out.vertex.u = blend(a.vertex.u, b.vertex.u, t);
  out.vertex.v = blend(a.vertex.v, b.vertex.v, t);
  return out;
}

void addCut(ModelPart& part, const std::array<Cut, 3>& triangle) {
  std::array<Vertex, 4> kept{};
  std::size_t count = 0;
  for (std::size_t i = 0; i < 3; ++i) {
    const Cut& a = triangle.at(i);
    const Cut& b = triangle.at((i + 1) % 3);
    if (a.side >= 0) kept.at(count++) = a.vertex;
    if ((a.side >= 0) != (b.side >= 0)) kept.at(count++) = between(a, b).vertex;
  }
  if (count < 3) return;
  const auto first = static_cast<std::uint32_t>(part.vertices.size());
  part.vertices.insert(part.vertices.end(), kept.begin(), kept.begin() + static_cast<std::ptrdiff_t>(count));
  for (std::uint32_t i = 2; i < count; ++i) {
    for (const std::uint32_t corner : {0U, i - 1, i}) part.indices.push_back(first + corner);
  }
}

class Boring {
 public:
  Boring(const Relief& relief, const GroundPatch& patch, const Dents* dents, std::span<const Bore> bores)
      : relief_(relief), patch_(patch), dents_(dents) {
    for (const Bore& bore : bores) {
      if (reaches(bore, relief, patch)) bores_.push_back(bore);
    }
    // Divide cada quadrado para a parede não ficar em facetas largas. Só depende do terreno: os vizinhos
    // usam a mesma grade.
    const float widest = std::max(relief.stepX(), relief.stepZ());
    parts_ = std::clamp(static_cast<int>(std::ceil(widest / 0.35F)), 1, 8);
    step_ = {relief.stepX() / static_cast<float>(parts_), 0, relief.stepZ() / static_cast<float>(parts_)};
    step_.y = std::min(step_.x, step_.z);
  }

  ModelPart run() && {
    surface();
    if (!bores_.empty()) inside();
    return std::move(out_);
  }

 private:
  // Um vértice do terreno no ponto x, z, em frações de quadrado contadas do pedaço.
  [[nodiscard]] Vertex on(float x, float z) const {
    const int column = std::clamp(static_cast<int>(std::floor(x)), 0, static_cast<int>(patch_.across) - 1);
    const int row = std::clamp(static_cast<int>(std::floor(z)), 0, static_cast<int>(patch_.along) - 1);
    const float right = x - static_cast<float>(column);
    const float down = z - static_cast<float>(row);
    const auto at = [&](int dx, int dz) {
      return relief_.vertex(patch_.column, patch_.row, column + dx, row + dz, dents_);
    };
    // Os dois triângulos do quadrado, com a mesma diagonal da física.
    const Vertex a = at(0, 0);
    const Vertex c = at(1, 1);
    const Vertex b = down >= right ? at(0, 1) : at(1, 0);
    const float shareC = down >= right ? right : down;
    const float shareB = down >= right ? down - right : right - down;
    const float shareA = 1 - shareB - shareC;
    return {.at = a.at * shareA + b.at * shareB + c.at * shareC,
            .u = (a.u * shareA) + (b.u * shareB) + (c.u * shareC),
            .normal = normalized(a.normal * shareA + b.normal * shareB + c.normal * shareC),
            .v = (a.v * shareA) + (b.v * shareB) + (c.v * shareC)};
  }

  // Um túnel pode furar a superfície deste quadrado?
  [[nodiscard]] bool isNear(int column, int row) const {
    Vec3 low{1e9F, 1e9F, 1e9F};
    Vec3 high{-1e9F, -1e9F, -1e9F};
    for (const auto& [x, z] : {std::pair{0, 0}, {1, 0}, {0, 1}, {1, 1}}) {
      const Vec3 at = relief_.vertex(patch_.column, patch_.row, column + x, row + z, dents_).at;
      low = {std::min(low.x, at.x), std::min(low.y, at.y), std::min(low.z, at.z)};
      high = {std::max(high.x, at.x), std::max(high.y, at.y), std::max(high.z, at.z)};
    }
    return std::ranges::any_of(bores_, [&](const Bore& bore) {
      const Box box = boxOf(bore);
      return box.low.x <= high.x && box.high.x >= low.x && box.low.y <= high.y && box.high.y >= low.y &&
             box.low.z <= high.z && box.high.z >= low.z;
    });
  }

  void surface() {
    const int across = static_cast<int>(patch_.across);
    const int along = static_cast<int>(patch_.along);
    for (int z = 0; z <= along; ++z) {
      for (int x = 0; x <= across; ++x)
        out_.vertices.push_back(relief_.vertex(patch_.column, patch_.row, x, z, dents_));
    }
    const std::uint32_t line = patch_.across + 1;
    for (int z = 0; z < along; ++z) {
      for (int x = 0; x < across; ++x) {
        if (isNear(x, z)) {
          pierced(x, z);
          continue;
        }
        const std::uint32_t at = (static_cast<std::uint32_t>(z) * line) + static_cast<std::uint32_t>(x);
        for (const std::uint32_t i : {at, at + line, at + line + 1, at, at + line + 1, at + 1})
          out_.indices.push_back(i);
      }
    }
  }

  // Um quadrado da superfície, sem o que cai dentro de um túnel.
  void pierced(int column, int row) {
    const auto corner = [&](int x, int z) {
      const float part = 1 / static_cast<float>(parts_);
      Cut cut{.vertex = on(static_cast<float>(column) + (static_cast<float>(x) * part),
                           static_cast<float>(row) + (static_cast<float>(z) * part))};
      cut.side = away(bores_, cut.vertex.at) + lip;
      return cut;
    };
    for (int z = 0; z < parts_; ++z) {
      for (int x = 0; x < parts_; ++x) {
        const Cut a = corner(x, z);
        const Cut b = corner(x, z + 1);
        const Cut c = corner(x + 1, z + 1);
        const Cut d = corner(x + 1, z);
        addCut(out_, {a, b, c});
        addCut(out_, {a, c, d});
      }
    }
  }

  // As paredes: um ponto em cada cubo que a divisa cruza, e um quadrado em cada aresta cruzada.
  void inside() {
    Vec3 low{1e9F, 1e9F, 1e9F};
    Vec3 high{-1e9F, -1e9F, -1e9F};
    for (const Bore& bore : bores_) {
      const Box box = boxOf(bore);
      low = {std::min(low.x, box.low.x), std::min(low.y, box.low.y), std::min(low.z, box.low.z)};
      high = {std::max(high.x, box.high.x), std::max(high.y, box.high.y), std::max(high.z, box.high.z)};
    }
    const auto line = [](float at, float step) { return static_cast<int>(std::floor(at / step)); };
    const int left = static_cast<int>(patch_.column) * parts_;
    const int top = static_cast<int>(patch_.row) * parts_;
    // Um cubo além de cada lado: os quadrados da borda usam os do vizinho.
    first_ = {std::max(line(low.x, step_.x) - 1, left - 1), line(low.y, step_.y) - 1,
              std::max(line(low.z, step_.z) - 1, top - 1)};
    const std::array<int, 3> last = {
        std::min(line(high.x, step_.x) + 2, left + (static_cast<int>(patch_.across) * parts_) + 1),
        line(high.y, step_.y) + 2,
        std::min(line(high.z, step_.z) + 2, top + (static_cast<int>(patch_.along) * parts_) + 1)};
    for (std::size_t i = 0; i < 3; ++i) count_.at(i) = last.at(i) - first_.at(i) + 1;
    if (count_[0] < 2 || count_[2] < 2) return;
    values_.resize(static_cast<std::size_t>(count_[0]) * static_cast<std::size_t>(count_[1]) *
                   static_cast<std::size_t>(count_[2]));
    for (int z = 0; z < count_[2]; ++z) {
      for (int y = 0; y < count_[1]; ++y) {
        for (int x = 0; x < count_[0]; ++x) values_[place(x, y, z)] = away(bores_, pointAt(x, y, z));
      }
    }
    cells_.assign(values_.size(), std::nullopt);
    for (int z = 0; z < count_[2]; ++z) {
      for (int y = 1; y < count_[1] - 1; ++y) {
        for (int x = 0; x < count_[0]; ++x) {
          const bool mineX =
              first_[0] + x >= left && first_[0] + x < left + (static_cast<int>(patch_.across) * parts_);
          const bool mineZ =
              first_[2] + z >= top && first_[2] + z < top + (static_cast<int>(patch_.along) * parts_);
          if (mineX && mineZ && x > 0 && z > 0) edges(x, y, z);
        }
      }
    }
  }

  [[nodiscard]] std::size_t place(int x, int y, int z) const {
    return (((static_cast<std::size_t>(z) * static_cast<std::size_t>(count_[1])) +
             static_cast<std::size_t>(y)) *
            static_cast<std::size_t>(count_[0])) +
           static_cast<std::size_t>(x);
  }
  [[nodiscard]] Vec3 pointAt(int x, int y, int z) const {
    return {static_cast<float>(first_[0] + x) * step_.x, static_cast<float>(first_[1] + y) * step_.y,
            static_cast<float>(first_[2] + z) * step_.z};
  }

  // As três arestas que saem deste ponto da grade.
  void edges(int x, int y, int z) {
    const float here = values_[place(x, y, z)];
    if (x + 1 < count_[0]) {
      edge(here, values_[place(x + 1, y, z)], {{{x, y - 1, z - 1}, {x, y, z - 1}, {x, y, z}, {x, y - 1, z}}});
    }
    if (y + 1 < count_[1]) {
      edge(here, values_[place(x, y + 1, z)], {{{x - 1, y, z - 1}, {x - 1, y, z}, {x, y, z}, {x, y, z - 1}}});
    }
    if (z + 1 < count_[2]) {
      edge(here, values_[place(x, y, z + 1)], {{{x - 1, y - 1, z}, {x, y - 1, z}, {x, y, z}, {x - 1, y, z}}});
    }
  }

  // Os quatro cubos em volta da aresta estão em sentido horário para quem olha no rumo dela.
  void edge(float from, float to, const std::array<std::array<int, 3>, 4>& around) {
    if ((from < 0) == (to < 0)) return;
    std::array<Cut, 4> corners;
    for (std::size_t i = 0; i < 4; ++i)
      corners.at(i) = cell(around.at(i)[0], around.at(i)[1], around.at(i)[2]);
    if (from < 0) std::swap(corners[1], corners[3]);
    addCut(out_, {corners[0], corners[1], corners[2]});
    addCut(out_, {corners[0], corners[2], corners[3]});
  }

  const Cut& cell(int x, int y, int z) {
    std::optional<Cut>& known = cells_[place(x, y, z)];
    if (known) return *known;
    Vec3 sum;
    float count = 0;
    const auto cross = [&](Vec3 a, float va, Vec3 b, float vb) {
      if ((va < 0) == (vb < 0)) return;
      sum = sum + a + (b - a) * (va / (va - vb));
      ++count;
    };
    for (int i = 0; i < 8; ++i) {
      const int dx = i % 2;
      const int dy = i / 2 % 2;
      const int dz = i / 4;
      for (const auto& [ex, ey, ez] : {std::array{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}) {
        if (dx + ex > 1 || dy + ey > 1 || dz + ez > 1) continue;
        const int ax = std::min(x + dx, count_[0] - 1);
        const int ay = std::min(y + dy, count_[1] - 1);
        const int az = std::min(z + dz, count_[2] - 1);
        const int bx = std::min(ax + ex, count_[0] - 1);
        const int by = std::min(ay + ey, count_[1] - 1);
        const int bz = std::min(az + ez, count_[2] - 1);
        cross(pointAt(ax, ay, az), values_[place(ax, ay, az)], pointAt(bx, by, bz),
              values_[place(bx, by, bz)]);
      }
    }
    known = finished(count > 0 ? sum * (1 / count) : pointAt(x, y, z));
    return *known;
  }

  [[nodiscard]] Cut finished(Vec3 at) const {
    const float near = step_.y * 0.5F;
    const auto along = [&](Vec3 way) {
      return away(bores_, at - way * near) - away(bores_, at + way * near);
    };
    const Vertex ground = on((at.x / relief_.stepX()) - static_cast<float>(patch_.column),
                             (at.z / relief_.stepZ()) - static_cast<float>(patch_.row));
    // Perto da boca, o chão de fora entra um pouco; a pedra toma conta conforme o túnel desce.
    const float deep = std::clamp((ground.at.y - at.y - 0.3F) / 1.7F, 0.0F, 1.0F);
    return {.vertex = {.at = at,
                       .u = 2 + deep,
                       .normal = normalized(Vec3{along({1, 0, 0}), along({0, 1, 0}), along({0, 0, 1})}),
                       .v = ground.v},
            // Só o que fica embaixo da terra.
            .side = ground.at.y - at.y};
  }

  const Relief& relief_;
  GroundPatch patch_;
  const Dents* dents_;
  std::vector<Bore> bores_;
  int parts_ = 1;
  Vec3 step_;
  std::array<int, 3> first_{}, count_{};
  std::vector<float> values_;
  std::vector<std::optional<Cut>> cells_;
  ModelPart out_;
};

}  // namespace

std::string writeBores(std::span<const Bore> bores) {
  std::string out;
  for (const Bore& bore : bores) {
    for (const float metres :
         {bore.from.x, bore.from.y, bore.from.z, bore.to.x, bore.to.y, bore.to.z, bore.radius})
      put(out, metres);
  }
  return out;
}

std::optional<std::vector<Bore>> readBores(std::string_view text) {
  std::vector<Bore> out;
  while (!text.empty()) {
    std::array<float, 7> n{};
    for (float& one : n) {
      const auto value = take(text);
      if (!value) return std::nullopt;
      one = *value;
    }
    if (!(n[6] >= leastBore && n[6] <= mostBore)) return std::nullopt;
    out.push_back({.from = {n[0], n[1], n[2]}, .to = {n[3], n[4], n[5]}, .radius = n[6]});
  }
  return out;
}

Bore rounded(const Bore& bore) {
  const auto back = readBores(writeBores({&bore, 1}));
  return back && !back->empty() ? back->front() : bore;
}

std::string GroundEdits::text() const {
  return bores.empty() ? dents.text() : dents.text() + mark + writeBores(bores);
}

bool GroundEdits::read(std::string_view text) {
  const std::size_t at = text.find(mark);
  bores.clear();
  if (at != std::string_view::npos) {
    auto known = readBores(text.substr(at + 1));
    if (!known) return false;
    bores = *std::move(known);
    text = text.substr(0, at);
  }
  return dents.read(text);
}

bool reaches(const Bore& bore, const Relief& relief, const GroundPatch& patch) {
  const Box box = boxOf(bore);
  // Dois quadrados de folga: a grade das paredes passa um pouco da divisa.
  const auto within = [](float low, float high, std::uint32_t first, std::uint32_t count, float step) {
    const auto from = static_cast<float>(first);
    return high >= (from - 2) * step && low <= (from + static_cast<float>(count) + 2) * step;
  };
  return within(box.low.x, box.high.x, patch.column, patch.across, relief.stepX()) &&
         within(box.low.z, box.high.z, patch.row, patch.along, relief.stepZ());
}

ModelPart boredPart(const Relief& relief, const GroundPatch& patch, const Dents* dents,
                    std::span<const Bore> bores) {
  return Boring(relief, patch, dents, bores).run();
}

}  // namespace adam
