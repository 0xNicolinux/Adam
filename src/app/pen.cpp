#include "app/pen.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include "base/image.hpp"
#include "render/overlay.hpp"

namespace adam {
namespace {

// A folha de letras que tools/abertura.py faz: 16 por 8 casas, com 100 pontos de letra em 128 de altura.
constexpr std::size_t columns = 16, rows = 8;
constexpr float slotWide = 0.76F, slotTall = 1.28F;  // em relação ao tamanho da letra
constexpr std::u32string_view extra = U"áâãàçéêíóôõúñüÁÂÃÇÉÍÓ·";

std::size_t slotOf(char32_t letter) {
  if (letter >= U' ' && letter <= U'~') return letter - U' ';
  const std::size_t at = extra.find(letter);
  return at == std::u32string_view::npos ? U'?' - U' ' : U'~' - U' ' + 1 + at;
}

std::uint8_t byteOf(float value) {
  return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0F, 1.0F) * 255));
}

std::array<float, 3> channels(std::uint32_t rgb) {
  return {static_cast<float>((rgb >> 16U) & 255U) / 255, static_cast<float>((rgb >> 8U) & 255U) / 255,
          static_cast<float>(rgb & 255U) / 255};
}

std::array<std::uint8_t, 4> colorOf(Ink ink) {
  const float alpha = std::clamp(ink.alpha, 0.0F, 1.0F);
  const auto [red, green, blue] = channels(ink.rgb);
  return {byteOf(red * alpha), byteOf(green * alpha), byteOf(blue * alpha), byteOf(alpha)};
}

}  // namespace

std::vector<char32_t> lettersOf(std::string_view text) {
  std::vector<char32_t> out;
  for (std::size_t i = 0; i < text.size(); ++i) {
    const auto first = static_cast<unsigned char>(text[i]);
    if (first >= 0xC0U && first < 0xE0U && i + 1 < text.size()) {
      const auto second = static_cast<unsigned char>(text[++i]);
      out.push_back(((first & 0x1FU) << 6U) | (second & 0x3FU));
    } else {
      out.push_back(first);
    }
  }
  return out;
}

Pen::Pen(std::vector<Overlay::Order>& to, Extent size, OverlayImage letters)
    : to_(to), size_{static_cast<float>(size.width), static_cast<float>(size.height)}, letters_(letters) {
  scale_ = std::min(size_[0] / width, size_[1] / height);
  left_ = (size_[0] - (width * scale_)) / 2;
  top_ = (size_[1] - (height * scale_)) / 2;
}

void Pen::quad(Point from, Point to, Point uvFrom, Point uvTo, std::array<std::uint8_t, 4> color) {
  if (color[3] == 0) return;
  const auto first = static_cast<std::uint32_t>(mesh_.vertices.size());
  mesh_.vertices.push_back({.at = {from.x, from.y}, .color = color, .uv = {uvFrom.x, uvFrom.y}});
  mesh_.vertices.push_back({.at = {to.x, from.y}, .color = color, .uv = {uvTo.x, uvFrom.y}});
  mesh_.vertices.push_back({.at = {to.x, to.y}, .color = color, .uv = {uvTo.x, uvTo.y}});
  mesh_.vertices.push_back({.at = {from.x, to.y}, .color = color, .uv = {uvFrom.x, uvTo.y}});
  for (const std::uint32_t corner : {0U, 1U, 2U, 0U, 2U, 3U}) mesh_.indices.push_back(first + corner);
}

void Pen::use(bool letters) {
  if (writing_ == letters) return;
  flush();
  writing_ = letters;
}

void Pen::box(Point corner, Point size, Ink ink) {
  use(false);
  quad(place(corner), place({corner.x + size.x, corner.y + size.y}), {}, {}, colorOf(ink));
}

void Pen::sheet(Ink ink) {
  use(false);
  quad({}, {size_[0], size_[1]}, {}, {}, colorOf(ink));
}

void Pen::letter(char32_t letter, Point center, float size, Ink ink) {
  use(true);
  const std::size_t slot = slotOf(letter);
  const Point half{size * slotWide / 2, size * slotTall / 2};
  const std::size_t row = slot / columns;
  const Point uv{static_cast<float>(slot % columns) / columns, static_cast<float>(row) / rows};
  quad(place({center.x - half.x, center.y - half.y}), place({center.x + half.x, center.y + half.y}), uv,
       {uv.x + (1.0F / columns), uv.y + (1.0F / rows)}, colorOf(ink));
}

void Pen::word(std::string_view text, Point center, float size, float step, Ink ink) {
  const std::vector<char32_t> all = lettersOf(text);
  float x = center.x - (step * static_cast<float>(all.size() - 1) / 2);
  for (const char32_t one : all) {
    letter(one, {x, center.y}, size, ink);
    x += step;
  }
}

void Pen::fan(OverlayMesh& mesh, std::span<const Point> around, Point center, Ink ink) const {
  const std::array<std::uint8_t, 4> color = colorOf(ink);
  const auto first = static_cast<std::uint32_t>(mesh.vertices.size());
  const Point middle = place(center);
  mesh.vertices.push_back({.at = {middle.x, middle.y}, .color = color});
  for (const Point& one : around) {
    const Point at = place(one);
    mesh.vertices.push_back({.at = {at.x, at.y}, .color = color});
  }
  const auto count = static_cast<std::uint32_t>(around.size());
  for (std::uint32_t i = 0; i < count; ++i) {
    for (const std::uint32_t corner : {0U, 1 + i, 1 + ((i + 1) % count)})
      mesh.indices.push_back(first + corner);
  }
}

void Pen::shape(std::span<const Point> around, Point center, Ink ink) {
  use(false);
  fan(mesh_, around, center, ink);
}

void Pen::draw(std::shared_ptr<const OverlayMesh> mesh, OverlayImage image,
               std::shared_ptr<const OverlayGradient> gradient) {
  to_.emplace_back(OverlayDraw{.place = {.mesh = std::move(mesh)},
                               .image = image,
                               .gradient = std::move(gradient),
                               .masked = spared_});
}

void Pen::flush() {
  if (mesh_.indices.empty()) return;
  draw(std::make_shared<const OverlayMesh>(std::exchange(mesh_, {})), writing_ ? letters_ : OverlayImage{});
}

void Pen::glow(Point center, float radius, Ink ink) {
  flush();
  const Point at = place(center);
  const float reach = radius * scale_;
  if (reach <= 0 || ink.alpha <= 0) return;
  auto gradient = std::make_shared<OverlayGradient>();
  gradient->kind = OverlayGradient::Kind::radial;
  gradient->count = 9;
  gradient->from = {at.x, at.y};
  gradient->along = {1 / reach, 1 / reach};
  const std::array<float, 3> color = channels(ink.rgb);
  for (std::uint32_t i = 0; i < gradient->count; ++i) {
    const float t = static_cast<float>(i) / static_cast<float>(gradient->count - 1);
    const float light = (1 - (t * t)) * (1 - (t * t)) * ink.alpha;
    // Opacidade zero: a cor só se soma.
    gradient->stops[i] = {.color = {color[0] * light, color[1] * light, color[2] * light, 0}, .place = t};
  }
  auto mesh = std::make_shared<OverlayMesh>();
  std::swap(*mesh, mesh_);
  quad({at.x - reach, at.y - reach}, {at.x + reach, at.y + reach}, {at.x - reach, at.y - reach},
       {at.x + reach, at.y + reach}, {255, 255, 255, 255});
  std::swap(*mesh, mesh_);
  draw(std::move(mesh), {}, std::move(gradient));
}

void Pen::vignette(float alpha) {
  flush();
  if (alpha <= 0) return;
  auto gradient = std::make_shared<OverlayGradient>();
  gradient->kind = OverlayGradient::Kind::radial;
  gradient->count = 3;
  gradient->from = {size_[0] / 2, size_[1] / 2};
  gradient->along = {1 / (size_[0] * 0.6F), 1 / (size_[1] * 0.75F)};
  gradient->stops[0] = {.color = {}, .place = 0.45F};
  gradient->stops[1] = {.color = {0, 0, 0, alpha * 0.4F}, .place = 0.75F};
  gradient->stops[2] = {.color = {0, 0, 0, alpha}, .place = 1.15F};
  auto mesh = std::make_shared<OverlayMesh>();
  std::swap(*mesh, mesh_);
  quad({}, {size_[0], size_[1]}, {}, {size_[0], size_[1]}, {255, 255, 255, 255});
  std::swap(*mesh, mesh_);
  draw(std::move(mesh), {}, std::move(gradient));
}

void Pen::open() {
  flush();
  to_.emplace_back(OverlayPush{});
  overSpare(true);
}

void Pen::close(float blur, float alpha) {
  flush();
  OverlayFilter soften{.kind = OverlayFilter::Kind::blur, .blur = blur * scale_};
  OverlayFilter fade;
  for (std::size_t i = 0; i < fade.matrix.size(); ++i) fade.matrix[i][i] = std::clamp(alpha, 0.0F, 1.0F);
  overSpare(false);
  to_.emplace_back(OverlayCompose{.from = 1, .to = 0, .masked = spared_, .filters = {soften, fade}});
  to_.emplace_back(OverlayPop{});
}

void Pen::spare(std::span<const Point> around, Point center) {
  flush();
  auto mesh = std::make_shared<OverlayMesh>();
  fan(*mesh, around, center, {});
  to_.emplace_back(OverlayMask{.place = {.mesh = std::move(mesh)}, .kind = OverlayMask::Kind::outside});
  hasSpare_ = spared_ = true;
}

void Pen::overSpare(bool wanted) {
  flush();
  spared_ = hasSpare_ && !wanted;
}

}  // namespace adam
