#include "shapes.hpp"
#include "third_party/earcut/earcut.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>

namespace adam {
namespace {
constexpr float pi = std::numbers::pi_v<float>;
// Remove pontos repetidos, que não têm direção.
void clean(Points &p, bool closed) {
  auto same = [](SDL_FPoint a, SDL_FPoint b) {
    return std::abs(a.x - b.x) < 1e-4f && std::abs(a.y - b.y) < 1e-4f;
  };
  p.erase(std::unique(p.begin(), p.end(), same), p.end());
  if (closed && p.size() > 1 && same(p.front(), p.back()))
    p.pop_back();
}
SDL_FPoint normal(SDL_FPoint a, SDL_FPoint b) {
  float dx = b.x - a.x, dy = b.y - a.y, d = std::hypot(dx, dy);
  return {dy / d, -dx / d};
}
// Deslocamento em quina (miter) por unidade de distância, limitado.
std::vector<SDL_FPoint> miters(const Points &p, bool closed) {
  size_t n = p.size();
  std::vector<SDL_FPoint> out(n);
  for (size_t i = 0; i < n; ++i) {
    bool first = !closed && i == 0, last = !closed && i == n - 1;
    auto a = first ? normal(p[0], p[1]) : normal(p[(i + n - 1) % n], p[i]);
    auto b = last ? a : normal(p[i], p[(i + 1) % n]);
    float x = a.x + b.x, y = a.y + b.y, d = x * x + y * y;
    if (d < 1e-6f)
      out[i] = a;
    else {
      float k = std::min(2 / d, 3 / std::sqrt(d));
      out[i] = {x * k, y * k};
    }
  }
  return out;
}
struct Box {
  float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;
};
SDL_FColor mix(const Paint &p, const Box &b, SDL_FPoint at) {
  float a = p.angle * pi / 180, x = std::cos(a), y = std::sin(a);
  float half = (std::abs(x) * (b.x1 - b.x0) + std::abs(y) * (b.y1 - b.y0)) / 2;
  float t = half > 0 ? ((at.x - (b.x0 + b.x1) / 2) * x +
                        (at.y - (b.y0 + b.y1) / 2) * y) /
                               (2 * half) +
                           .5f
                     : 0;
  t = std::clamp(t, 0.f, 1.f);
  auto l = [t](float u, float v) { return u + (v - u) * t; };
  return {l(p.from.r, p.to.r), l(p.from.g, p.to.g), l(p.from.b, p.to.b),
          l(p.from.a, p.to.a)};
}
// Liga dois anéis de vértices com os mesmos n pontos.
void band(Mesh &m, int a, int b, int n, bool closed) {
  for (int i = 0; i < (closed ? n : n - 1); ++i) {
    int j = (i + 1) % n;
    m.index.insert(m.index.end(),
                   {a + i, a + j, b + j, a + i, b + j, b + i});
  }
}
} // namespace

Mesh fill(Points p, const Paint &paint, float fringe) {
  Mesh m;
  clean(p, true);
  int n = int(p.size());
  if (n < 3)
    return m;
  Box box;
  float area = 0;
  for (int i = 0; i < n; ++i) {
    auto a = p[i], b = p[(i + 1) % n];
    area += a.x * b.y - b.x * a.y;
    box = {std::min(box.x0, a.x), std::min(box.y0, a.y),
           std::max(box.x1, a.x), std::max(box.y1, a.y)};
  }
  std::vector<std::vector<std::array<float, 2>>> polygon(1);
  for (auto q : p)
    polygon[0].push_back({q.x, q.y});
  for (auto k : mapbox::earcut<std::uint32_t>(polygon))
    m.index.push_back(int(k));
  if (fringe <= 0) {
    for (auto q : p)
      m.vertices.push_back({q, mix(paint, box, q), {}});
    return m;
  }
  auto offset = miters(p, true);
  float side = area > 0 ? fringe / 2 : -fringe / 2;
  for (int i = 0; i < n; ++i) {
    SDL_FPoint q{p[i].x - offset[i].x * side, p[i].y - offset[i].y * side};
    m.vertices.push_back({q, mix(paint, box, p[i]), {}});
  }
  for (int i = 0; i < n; ++i) {
    SDL_FPoint q{p[i].x + offset[i].x * side, p[i].y + offset[i].y * side};
    auto c = mix(paint, box, p[i]);
    c.a = 0;
    m.vertices.push_back({q, c, {}});
  }
  band(m, 0, n, n, true);
  return m;
}
Mesh stroke(Points p, bool closed, float width, SDL_FColor color,
            float fringe) {
  Mesh m;
  clean(p, closed);
  int n = int(p.size());
  if (n < 2 || width <= 0)
    return m;
  closed = closed && n > 2;
  auto offset = miters(p, closed);
  // Linhas mais finas que a borda somem aos poucos pelo alfa.
  if (fringe > 0 && width < fringe) {
    color.a *= width / fringe;
    width = fringe;
  }
  auto ring = [&](float distance, float alpha) {
    int start = int(m.vertices.size());
    auto c = color;
    c.a *= alpha;
    for (int i = 0; i < n; ++i)
      m.vertices.push_back({{p[i].x + offset[i].x * distance,
                             p[i].y + offset[i].y * distance},
                            c,
                            {}});
    return start;
  };
  float half = width / 2;
  if (fringe <= 0) {
    int a = ring(-half, 1), b = ring(half, 1);
    band(m, a, b, n, closed);
    return m;
  }
  float soft = fringe / 2;
  int a = ring(-half - soft, 0), b = ring(-half + soft, 1),
      c = ring(half - soft, 1), d = ring(half + soft, 0);
  band(m, a, b, n, closed);
  band(m, b, c, n, closed);
  band(m, c, d, n, closed);
  return m;
}
Points circle(float x, float y, float r, float detail) {
  // O erro da corda fica abaixo de um décimo de pixel.
  int n = std::clamp(int(std::sqrt(std::abs(r) * detail) * 7.1f), 12, 256);
  Points p;
  for (int k = 0; k < n; ++k) {
    float a = k * 2 * pi / n;
    p.push_back({x + r * std::cos(a), y + r * std::sin(a)});
  }
  return p;
}
Points roundBox(float x, float y, float w, float h, float r, float detail) {
  r = std::clamp(r, 0.f, std::max(0.f, std::min(w, h) / 2));
  if (r == 0)
    return {{x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}};
  int n = std::clamp(int(std::sqrt(r * detail) * 1.8f), 2, 64);
  Points p;
  const SDL_FPoint centers[] = {{x + w - r, y + r},
                                {x + w - r, y + h - r},
                                {x + r, y + h - r},
                                {x + r, y + r}};
  for (int corner = 0; corner < 4; ++corner)
    for (int k = 0; k <= n; ++k) {
      float a = (corner - 1 + float(k) / n) * pi / 2;
      p.push_back({centers[corner].x + r * std::cos(a),
                   centers[corner].y + r * std::sin(a)});
    }
  return p;
}
} // namespace adam
