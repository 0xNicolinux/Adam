#include "render/lights.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <functional>
#include <numbers>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "base/error.hpp"
#include "estado/schema.hpp"
#include "gpu/types.hpp"
#include "render/bounce.hpp"
#include "render/clusters.hpp"
#include "render/cull.hpp"
#include "render/frame_data.hpp"
#include "render/matrix.hpp"
#include "render/scene.hpp"

namespace adam {
namespace {

constexpr std::size_t maxLamps = 256;
constexpr std::size_t maxShadows = lampSlots;
constexpr float lampNear = 0.05F;
// Folga em volta de cada pedaço, em pontos. Cobre a borda macia e o deslocamento de light.slang; com
// menos, aparecem riscos de luz onde duas vistas se encontram.
constexpr float border = 12;

// spread é a distância entre as leituras que suavizam a borda, em pontos da sombra.
// side é o lado da imagem que tem o pedaço.
ShadowView shadowView(const Matrix& matrix, Rect tile, std::uint32_t side, float texel, float spread) {
  const auto whole = static_cast<float>(side);
  return {.data = {.matrix = matrix,
                   .tile = {static_cast<float>(tile.x) / whole, static_cast<float>(tile.y) / whole,
                            static_cast<float>(tile.width) / whole, static_cast<float>(tile.height) / whole},
                   .texel = {texel, 0, spread, 0}},
          .tile = tile,
          .drawings = {}};
}

Matrix sunMatrix(const Scene& scene, float radius) {
  const Matrix camera = lookAt(scene.view.toward + scene.sky.sunFrom * (radius * 2), scene.view.toward);
  return parallel(radius, radius, 0, radius * 4) * camera;
}

// As esferas que as quatro sombras do sol cobrem. O tamanho não muda enquanto a câmera anda.
std::array<Ball, cascades> sunBalls(const View& view, float aspect) {
  std::array<Ball, cascades> out;
  if (view.lens <= 0) {
    // Sem perspectiva tudo aparece do mesmo tamanho: a primeira cobre a tela, e as outras, o chão inclinado.
    float radius = view.span / 2 * std::hypot(1.0F, aspect);
    for (Ball& ball : out) {
      ball = {.at = view.toward, .radius = radius};
      radius *= 2.5F;
    }
    return out;
  }
  const Vec3 ahead = normalized(view.toward - view.eye);
  const float corner = std::tan(view.lens * std::numbers::pi_v<float> / 360) * std::hypot(1.0F, aspect);
  const float square = corner * corner;
  // A primeira vai até um pouco depois do que a câmera olha, em degraus, para não tremer com ela.
  const float subject = std::clamp(length(view.toward - view.eye) * 1.3F, 3.0F, 40.0F);
  float end = std::exp2(std::ceil(std::log2(subject) * 2) / 2);
  float start = 0;
  for (Ball& ball : out) {
    // A menor esfera em volta de um trecho da vista passa pelos cantos dele.
    const float middle = std::min((start + end) / 2 * (1 + square), end);
    ball = {.at = view.eye + ahead * middle, .radius = std::hypot(end - middle, end * corner)};
    start = end * 0.85F;  // um trecho invade o outro, para a troca ser gradual
    end *= 2.7F;
  }
  return out;
}

void addSun(const Scene& scene, float aspect, const Slack& slack, FrameInput& input) {
  Matrix turn = lookAt(scene.sky.sunFrom, {});
  for (Row& row : turn) row[3] = 0;
  turn[3][3] = 1;
  float top = -1e9F;
  for (const Ball& ball : input.balls) top = std::max(top, dot(ball.at, scene.sky.sunFrom) + ball.radius);
  const std::uint32_t sunSize = input.sunSide / 2;
  // Em uma imagem maior, os pontos são menores, e a borda macia pede leituras mais afastadas.
  const float wider = std::max(static_cast<float>(input.sunSide) / atlasSize, 1.0F);
  std::uint32_t index = 0;
  for (const Ball& ball : sunBalls(scene.view, aspect)) {
    if (const auto& kept = input.sunKept.at(index)) {
      const Rect tile{
          .x = (index % 2) * sunSize, .y = (index / 2) * sunSize, .width = sunSize, .height = sunSize};
      input.views.push_back({.data = *kept, .tile = tile, .drawings = {}, .sparks = {}, .kept = true});
      ++index;
      continue;
    }
    const float zoom = 1 - (2 * border / static_cast<float>(sunSize));
    const float half = ball.radius / zoom;
    const float texel = 2 * half / static_cast<float>(sunSize);
    // Anda aos saltos de um ponto da sombra: senão, a borda dela treme enquanto a câmera se move.
    const auto snapped = [texel](float value) { return std::round(value / texel) * texel; };
    Matrix camera = turn;
    camera[0][3] = -snapped(dot({turn[0][0], turn[0][1], turn[0][2]}, ball.at));
    camera[1][3] = -snapped(dot({turn[1][0], turn[1][1], turn[1][2]}, ball.at));
    // De quem faz sombra, por mais alto que esteja, até o fundo da esfera.
    const float height = dot(ball.at, scene.sky.sunFrom);
    const float highest = std::max(top, height + ball.radius) + 0.1F;
    camera[2][3] = -highest;
    const Matrix matrix = parallel(half, half, 0, highest - height + (ball.radius * 2)) * camera;
    // De perto a borda fica com uns 3 cm, e não fina como o ponto da sombra.
    ShadowView view = shadowView(
        matrix, {.x = (index % 2) * sunSize, .y = (index / 2) * sunSize, .width = sunSize, .height = sunSize},
        input.sunSide, texel, (texel * wider < 0.008F ? 2.0F : 1.0F) * wider);
    // O que cabe em um ponto da sombra não chega a escurecer nada.
    view.drawings = pick(input, Sight(matrix), {}, true, slack, texel / 2);
    input.views.push_back(std::move(view));
    ++index;
  }
}

Rect lampTile(std::uint32_t index, std::uint32_t size) {
  const std::uint32_t side = atlasSize / size;
  return {.x = (index % side) * size, .y = (index / side) * size, .width = size, .height = size};
}

void addLampViews(const Lamp& lamp, std::uint32_t size, const Slack& slack, std::uint32_t place,
                  FrameInput& input) {
  constexpr std::array<Vec3, 6> faces = {
      {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}};
  const float zoom = 1 - (2 * border / static_cast<float>(size));
  for (const Vec3 face : faces) {
    const Matrix matrix = perspective(zoom, zoom, lampNear) * lookAt(lamp.at, lamp.at + face);
    ShadowView view =
        shadowView(matrix, lampTile(place, size), atlasSize, 2 / (static_cast<float>(size) * zoom), 1);
    view.drawings = pick(input, Sight(matrix), Ball{.at = lamp.at, .radius = lamp.reach}, true, slack);
    view.place = place++;
    view.from = lamp.at;
    input.views.push_back(std::move(view));
  }
}

// O lugar de cada lâmpada no atlas. A que já estava nele fica onde está: a sombra dela pode servir de novo.
std::vector<std::uint32_t> placesOf(std::span<const std::pair<float, const Lamp*>> lamps, std::size_t room,
                                    FrameInput& input) {
  const auto known = std::span(input.lampPlaces).first(room);
  std::vector<bool> taken(room);
  std::vector<std::optional<std::uint32_t>> found(lamps.size());
  for (std::size_t i = 0; i < lamps.size(); ++i) {
    for (std::uint32_t place = 0; place < room && !found[i]; ++place) {
      const std::optional<Vec3>& there = known[place];
      const Vec3 at = lamps[i].second->at;
      // Na altura há folga: a curva do planeta a muda enquanto a câmera anda.
      if (taken[place] || !there || there->x != at.x || there->z != at.z || std::abs(there->y - at.y) > 0.25F)
        continue;
      found[i] = place;
      taken[place] = true;
      known[place] = at;
    }
  }
  // As novas ficam primeiro com o que está vazio.
  const auto fill = [&](bool empty) {
    std::uint32_t place = 0;
    for (std::size_t i = 0; i < lamps.size(); ++i) {
      if (found[i]) continue;
      while (place < room && (taken[place] || (empty && known[place]))) ++place;
      if (place == room) return;
      found[i] = place;
      taken[place] = true;
      known[place] = lamps[i].second->at;
    }
  };
  fill(true);
  fill(false);
  std::vector<std::uint32_t> out;
  out.reserve(found.size());
  for (const auto& place : found) out.push_back(place.value_or(0));
  return out;
}

}  // namespace

ShadowViewData sunView(const Scene& scene, float radius, std::uint32_t size) {
  // O segundo número do texel é quantos metros a profundidade de 0 a 1 cobre.
  return {.matrix = sunMatrix(scene, radius),
          .tile = {0, 0, 1, 1},
          .texel = {2 * radius / static_cast<float>(size), radius * 4, 1, 0}};
}

Result<void> addLights(const Scene& scene, float aspect, const Slack& slack, FrameInput& input) {
  addSun(scene, aspect, slack, input);
  // Quem não alcança nada do que aparece não gasta nada, a não ser que ilumine algo por perto, que rebate
  // para cá.
  const Sight sight(input.frame.clip);
  constexpr std::size_t nearby = 2;  // até que cubo de blocos isso conta
  const float half = input.grid.cells[nearby] * gridSide / 2;
  const Vec3 middle = input.grid.corners[nearby] + Vec3{half, half, half};
  const auto rebounds = [&](const Lamp& lamp) {
    if (half <= 0) return false;
    const Vec3 off = lamp.at - middle;
    const Vec3 out{std::max(std::abs(off.x) - half, 0.0F), std::max(std::abs(off.y) - half, 0.0F),
                   std::max(std::abs(off.z) - half, 0.0F)};
    return length(out) < lamp.reach;
  };
  std::vector<std::pair<float, const Lamp*>> seen;
  std::vector<std::pair<float, const Lamp*>> hidden;
  for (const Lamp& lamp : scene.lamps) {
    const bool direct = sight.sees({.at = lamp.at, .radius = lamp.reach});
    const float away = std::max(length(lamp.at - scene.view.toward), 1.0F);
    const float counts = length(lamp.light) * lamp.reach / away;
    if (direct) seen.emplace_back(counts, &lamp);
    if (!direct && rebounds(lamp)) hidden.emplace_back(counts, &lamp);
  }
  if (seen.size() > maxLamps) {
    return std::unexpected(Error{std::format("{} lâmpadas à vista; o máximo é {}", seen.size(), maxLamps)});
  }
  // Se forem muitas, as que menos contam na imagem ficam sem sombra.
  if (seen.size() > maxShadows)
    std::ranges::stable_sort(seen, std::ranges::greater{}, &std::pair<float, const Lamp*>::first);
  // As de fora da vista só entram se couberem com sombra: sem ela, a luz atravessaria as paredes.
  std::ranges::stable_sort(hidden, std::ranges::greater{}, &std::pair<float, const Lamp*>::first);
  const std::size_t room = maxShadows - std::min(seen.size(), maxShadows);
  hidden.resize(std::min(hidden.size(), room));
  seen.insert(seen.end(), hidden.begin(), hidden.end());
  // O tamanho depende de quantas há, e não de quantas aparecem: assim a borda da sombra não muda ao andar.
  const std::size_t views = std::min(scene.lamps.size(), maxShadows) * 6;
  const std::uint32_t size = views <= 16 ? 1024 : (views <= 64 ? 512 : 256);
  const std::vector<std::uint32_t> places =
      placesOf(std::span(seen).first(std::min(seen.size(), maxShadows)), views / 6, input);
  for (std::size_t i = 0; i < seen.size(); ++i) {
    const Lamp& lamp = *seen[i].second;
    const bool shaded = i < maxShadows;
    input.lamps.push_back({.at = lamp.at,
                           .reach = lamp.reach,
                           .light = lamp.light,
                           .firstView = shaded ? static_cast<std::uint32_t>(input.views.size()) : noShadow});
    if (shaded) addLampViews(lamp, size, slack, places[i] * 6, input);
  }
  std::vector<Ball> balls;
  balls.reserve(input.lamps.size());
  for (const LampData& lamp : input.lamps) balls.push_back({.at = lamp.at, .radius = lamp.reach});
  input.clusters = clustersOf(input.frame.clip, scene.view.lens > 0, balls);
  return {};
}

}  // namespace adam
