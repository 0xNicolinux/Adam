#include "app/opening.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <iterator>
#include <numbers>
#include <span>
#include <string_view>
#include <vector>

#include "app/opening_art.hpp"
#include "app/pen.hpp"
#include "base/error.hpp"
#include "base/image.hpp"
#include "base/png.hpp"
#include "render/overlay.hpp"
#include "render/renderer.hpp"

namespace adam {
namespace {

constexpr unsigned char letterBytes[] = {
#embed "opening_letters.png"
};
constexpr unsigned char soundBytes[] = {
#embed "opening_sound.flac"
};

using Ramp = std::array<std::uint32_t, 5>;  // da sombra para a luz
constexpr Ramp ash = {0x1c1613, 0x3a302a, 0x5d4f45, 0x87766a, 0xb5a496};
constexpr Ramp ember = {0x4a1607, 0x96330a, 0xdc5c12, 0xff9a3c, 0xffe6bb};
constexpr Ramp blue = {0x0a4563, 0x0f7aa8, 0x22b4e4, 0x74dcf8, 0xd6f6ff};
constexpr Ramp pulp = {0xa8804c, 0xd6b47a, 0xf3dfae, 0xfff3d6, 0xd9f7ff};  // da casca para a luz
constexpr std::uint32_t white = 0xfff3df, amber = 0xdd8a4a, dark = 0x050406;

constexpr float turn = 2 * std::numbers::pi_v<float>;
constexpr float cellWide = 4, cellTall = 6;  // de um caractere da maçã
constexpr float letterSize = cellWide / Pen::advance;
constexpr float creditSize = 14;
constexpr Point corner{480 - (38.5F * cellWide), 40};     // da maçã na folha
constexpr Point biteAt{49 * cellWide, 38 * cellTall};     // o meio da mordida, a partir dali
constexpr Point footAt{38.5F * cellWide, 46 * cellTall};  // o ponto que não anda quando ela respira

float hash(float a, float b) {
  const double v = std::sin((double{a} * 127.1) + (double{b} * 311.7)) * 43758.5453;
  return static_cast<float>(v - std::floor(v));
}
float unit(float v) { return std::clamp(v, 0.0F, 1.0F); }
float ease(float v) { return 1 - std::pow(1 - unit(v), 3.0F); }
float smooth(float v) {
  v = unit(v);
  return v * v * (3 - (2 * v));
}
float between(float from, float to, float part) { return from + ((to - from) * part); }
Point between(Point from, Point to, float part) {
  return {between(from.x, to.x, part), between(from.y, to.y, part)};
}
std::uint32_t mix(std::uint32_t from, std::uint32_t to, float part) {
  std::uint32_t out = 0;
  for (const std::uint32_t shift : {16U, 8U, 0U}) {
    const auto one = static_cast<float>((from >> shift) & 255U),
               other = static_cast<float>((to >> shift) & 255U);
    out |= static_cast<std::uint32_t>(std::lround(between(one, other, unit(part)))) << shift;
  }
  return out;
}
std::uint32_t pick(const Ramp& from, float tone) {
  const float at = unit(tone) * static_cast<float>(from.size() - 1);
  const auto low = std::min(static_cast<std::size_t>(at), from.size() - 2);
  return mix(from[low], from[low + 1], at - static_cast<float>(low));
}

// A borda da mordida em uma direção: torta, com quatro dentes largos em cima e cinco estreitos embaixo.
float rimAt(float angle) {
  const float tilted = angle + 0.42F, up = std::sin(tilted);
  const float arc = std::pow(
      std::pow(std::abs(std::cos(tilted)) / 68, 2.2F) + std::pow(std::abs(up) / 60, 2.2F), -1 / 2.2F);
  const float teeth = up < 0 ? std::sin(tilted * 4) : std::sin(tilted * 5);
  const float notch = 1 - std::pow(std::abs(teeth), 0.6F);
  return arc * (1 + (0.07F * std::sin((2 * angle) + 0.6F)) + (0.04F * std::sin((3 * angle) + 2)) -
                (0.17F * notch * std::sqrt(std::abs(up))));
}

// A abertura no fundo dela, por onde a luz sai e o jogo aparece: a união de quatro círculos.
float holeAt(float angle) {
  constexpr std::array<std::array<float, 3>, 4> circles = {
      {{0, 0, 25}, {-17, 3, 18}, {18, -4, 20}, {5, 6, 23}}};
  float most = 0;
  for (const auto& [x, y, radius] : circles) {
    const float along = (x * std::cos(angle)) + (y * std::sin(angle));
    const float inside = (radius * radius) - ((x * x) + (y * y) - (along * along));
    if (inside > 0) most = std::max(most, along + std::sqrt(inside));
  }
  return most;
}

std::vector<Point> outline(float (*radius)(float), Point center, float scale, float more = 0) {
  constexpr int corners = 160;
  std::vector<Point> out;
  out.reserve(corners);
  for (int i = 0; i < corners; ++i) {
    const float angle = static_cast<float>(i) * turn / corners;
    const float far = (radius(angle) + more) * scale;
    out.push_back({center.x + (std::cos(angle) * far), center.y + (std::sin(angle) * far)});
  }
  return out;
}

// A luz de uma lâmpada em cima e à esquerda, sobre uma bola com a cova do caule.
float shadeAt(Point at) {
  const float x = (at.x - (38.5F * cellWide)) / 146, y = (at.y - (39 * cellTall)) / 124;
  const float z = std::sqrt(std::max(0.0F, 1 - (x * x) - (y * y)));
  const float lamp = std::max(0.0F, (x * -0.52F) + (y * -0.56F) + (z * 0.64F));
  const float dent = std::exp(-((x * x * 14) + ((y + 0.86F) * (y + 0.86F) * 26)));
  return unit((0.1F + (0.62F * lamp) + (0.34F * std::pow(lamp, 9.0F))) * (1 - (0.6F * dent)));
}

// O nome: as letras chegam uma a uma e se juntam até o lugar delas.
void sign(Pen& pen, std::string_view text, float age, float alpha) {
  const std::vector<char32_t> letters = lettersOf(text);
  const float step = 46 + (20 * (1 - ease(age / 50)));
  const float middle = static_cast<float>(letters.size() - 1) / 2;
  for (std::size_t i = 0; i < letters.size(); ++i) {
    const auto n = static_cast<float>(i);
    pen.letter(letters[i], {480 + ((n - middle) * step), 474}, 38,
               {white, smooth((age - (n * 7)) / 18) * alpha});
  }
}

// A luz que se abre com a mordida: de 0 a 1.
float openingAt(float time) { return ease((time - Opening::bite) / 9); }
float diveAt(float time) { return unit((time - Opening::enter) / Opening::dive); }

}  // namespace

Point Opening::Camera::see(Point point) const {
  return {at.x + ((point.x - biteAt.x) * zoom), at.y + ((point.y - biteAt.y) * zoom)};
}

std::span<const std::byte> Opening::sound() { return std::as_bytes(std::span(soundBytes)); }

Result<Opening> Opening::open(Renderer& renderer) {
  const auto image = readPng(std::as_bytes(std::span(letterBytes)));
  if (!image) return std::unexpected(image.error());
  const auto letters = renderer.keep(overlayLevels(*image));
  if (!letters) return std::unexpected(letters.error());
  return Opening(*letters);
}

Opening::Opening(OverlayImage letters) : letters_(letters) {
  for (const ArtRow& row : leafArt) {
    for (std::size_t i = 0; i < row.text.size(); ++i) {
      if (row.text[i] != ' ') add(row.row, row.column + static_cast<int>(i), row.text[i], true);
    }
  }
  for (const ArtRow& row : bodyArt) {
    const std::string_view text = row.text;
    int last = row.column + static_cast<int>(text.size()) - 1;
    std::size_t kept = text.size();
    if (row.row >= 27 && row.row <= 46) {
      // Na marca a mordida é do lado direito. Aqui esse lado volta inteiro, espelho do esquerdo.
      kept = text.find_last_not_of("01/\\@:;") + 1;
      last = std::max(last, 77 - row.column);
    }
    for (int column = row.column; column <= last; ++column) {
      const auto i = static_cast<std::size_t>(column - row.column);
      const auto mirror = static_cast<std::size_t>(last - column);
      add(row.row, column, i < kept ? text[i] : text[mirror], false);
    }
    const auto down = static_cast<float>(row.row);
    spans_.push_back({.row = down,
                      .from = static_cast<float>(row.column),
                      .to = static_cast<float>(last),
                      .lit = breath + ((down - 20) * cellTall * 0.13F)});
  }
  float seed = 1;
  for (const ArtBit& bit : bitArt) {
    bits_.push_back({.at = {(bit.x - 177.2F) / 8.93F * cellWide, (bit.y - 98.8F) / 13.54F * cellTall},
                     .letter = bit.letter,
                     .a = hash(seed, 5),
                     .b = hash(seed, 8)});
    seed += 3;
  }
}

void Opening::add(int row, int column, char letter, bool leafy) {
  const auto r = static_cast<float>(row), c = static_cast<float>(column);
  Cell cell{.at = {c * cellWide, r * cellTall}, .letter = letter, .leaf = leafy};
  cell.a = hash(r, c);
  cell.b = hash(c + 9, r + 3);
  const float stem = std::hypot(cell.at.x - (37.5F * cellWide), cell.at.y - (21 * cellTall));
  if (leafy) {
    cell.lit = leaf + (stem * 0.16F) + (cell.a * 4);  // a cor sobe pelo caule
    cell.shade = 0.34F + (0.3F * cell.a) + (0.16F * std::sin((c * 0.5F) - (r * 0.9F)));
  } else {
    cell.lit = breath + (stem * 0.12F) + (cell.a * 4);  // o sopro entra pelo caule e desce
    cell.shade = shadeAt(cell.at);
    const Point from{cell.at.x - biteAt.x, cell.at.y - biteAt.y};
    cell.far = std::hypot(from.x, from.y);
    cell.away = {from.x / std::max(cell.far, 1.0F), from.y / std::max(cell.far, 1.0F)};
    const float angle = std::atan2(from.y, from.x), rim = rimAt(angle);
    cell.rim = cell.far - rim;
    cell.bitten = cell.rim < 0;
    cell.edge = !cell.bitten && cell.rim < 4.5F;
    if (cell.bitten && cell.far > holeAt(angle) - 1) {
      cell.flesh = unit(-cell.rim / std::max(1.0F, rim - holeAt(angle)));  // 0 na casca, 1 na beira da luz
      constexpr std::string_view grains = ":;=ocoa8";
      cell.grain = grains[static_cast<std::size_t>((cell.b * 3) + ((1 - cell.flesh) * 4))];
    }
  }
  cells_.push_back(cell);
}

// Escreve uma linha e devolve quantas letras ela tem.
std::size_t Opening::line(std::string_view text, float x, float y, float born, std::uint32_t rgb) {
  const std::size_t before = motes_.size();
  for (const char32_t one : lettersOf(text)) {
    if (one != U' ') {
      // Partem de fora para dentro e de cima para baixo.
      const float early = 1 - unit(std::abs(x - 480) / 210);
      const float leaves = gather + (26 * hash(x, y)) + (12 * early) + (10 * y / Pen::height);
      motes_.push_back({.at = {x, y}, .letter = one, .rgb = rgb, .born = born, .leaves = leaves});
    }
    x += creditSize * Pen::advance;
  }
  return motes_.size() - before;
}

// Uma linha por peça, como no fim de um filme: o nome à esquerda do meio, o que ela faz à direita.
void Opening::write(bool portuguese) {
  constexpr float tall = 22, gap = 14, step = creditSize * Pen::advance;
  constexpr float top = 284 - (tall * static_cast<float>(std::size(thanks) - 1) / 2);
  motes_.clear();
  std::vector<std::size_t> ends;
  const std::string_view title = portuguese ? "feita com" : "made with";
  line(title, 480 - (step * static_cast<float>(title.size() - 1) / 2), top - 36, credits, blue[3]);
  ends.push_back(motes_.size());
  float y = top, born = credits + 12;
  for (const Thanks& one : thanks) {
    line(one.name, 480 - gap - (step * static_cast<float>(one.name.size() - 1)), y, born, white);
    line(one.does[portuguese ? 0 : 1], 480 + gap, y, born, amber);
    ends.push_back(motes_.size());
    y += tall;
    born += 3;
  }
  // Cada ponto da maçã sai da letra que está mais ou menos onde ele está: o texto inteiro se fecha nela.
  for (Cell& cell : cells_) {
    const auto lines = static_cast<float>(ends.size());
    const float down = unit((cell.at.y / (60 * cellTall)) + ((cell.a - 0.5F) * 0.12F));
    const auto row = std::min(static_cast<std::size_t>(down * lines), ends.size() - 1);
    const std::size_t first = row == 0 ? 0 : ends[row - 1], count = ends[row] - first;
    const float across = unit((cell.at.x / (77 * cellWide)) + ((cell.b - 0.5F) * 0.2F));
    cell.from = first + std::min(static_cast<std::size_t>(across * static_cast<float>(count)), count - 1);
  }
}

Opening::Camera Opening::cameraAt(float time, float breathing) {
  const float deep = diveAt(time);
  const float kick = time >= bite ? std::exp(-(time - bite) / 7) : 0;
  const float wait = time < bite ? smooth((time - bite + 14) / 14) : 0;
  Camera camera;
  camera.zoom = (1 + (0.05F * smooth((time - breath) / 190))) *
                (1 + (0.025F * breathing) + (0.03F * wait) - (0.035F * kick)) *
                std::exp(3.6F * std::pow(deep, 1.6F));
  // A base da maçã fica parada; na entrada, a mordida vai ao meio.
  const Point foot{corner.x + footAt.x, corner.y + footAt.y};
  const Point rest{foot.x + ((biteAt.x - footAt.x) * camera.zoom),
                   foot.y + ((biteAt.y - footAt.y) * camera.zoom)};
  camera.at = rest;
  if (deep > 0)
    camera.at = between({corner.x + biteAt.x, corner.y + biteAt.y}, {480, 270}, smooth(deep * 1.5F));
  camera.at.x -= 8 * kick * std::cos(time * 1.9F);
  camera.at.y += 5 * kick * std::sin(time * 2.3F);
  return camera;
}

// Os créditos, até a hora em que cada letra parte.
void Opening::dust(Pen& pen, float time) const {
  if (time > breath) return;
  for (const Mote& mote : motes_) {
    const float alpha = smooth((time - mote.born) / 14) * (1 - unit((time - mote.leaves) / 5));
    if (alpha > 0) pen.letter(mote.letter, mote.at, creditSize, {mote.rgb, alpha});
  }
}

// O halo é a própria silhueta borrada: laranja no corpo, azul nas folhas. O miolo escuro dá contraste.
void Opening::halo(Pen& pen, const Camera& camera, float time, float breathing) const {
  if (time < breath) return;
  const float zoom = camera.zoom;
  const auto bar = [&](float x, float y, float wide, float tall, Ink ink) {
    pen.box(camera.see({x, y}), {wide * zoom, tall * zoom}, ink);
  };
  pen.open();
  for (const Span& span : spans_) {
    bar((span.from - 1) * cellWide, (span.row * cellTall) - 4, (span.to - span.from + 2) * cellWide,
        cellTall + 3, {0xb84410, smooth((time - span.lit) / 16)});
  }
  pen.close(9 * zoom, 0.42F + (0.4F * breathing));
  pen.open();
  for (const ArtRow& row : leafArt) {
    const auto wide = static_cast<float>(row.text.size()), down = static_cast<float>(row.row);
    const auto from = static_cast<float>(row.column);
    const float stem = std::hypot((from + (wide / 2) - 37.5F) * cellWide, (down - 21) * cellTall);
    bar((from - 1) * cellWide, (down * cellTall) - 4, (wide + 1) * cellWide, cellTall + 2,
        {0x1096cc, smooth((time - leaf - (stem * 0.16F)) / 20)});
  }
  pen.close(6 * zoom, 0.4F);
  pen.open();
  for (const Span& span : spans_) {
    bar((span.from + 0.5F) * cellWide, (span.row * cellTall) - 3, (span.to - span.from - 1) * cellWide,
        cellTall, {0x120704, smooth((time - span.lit) / 16)});
  }
  pen.close(2 * zoom, 0.96F);
}

// A polpa atrás dos caracteres, o brilho em volta da abertura e a luz dentro dela, que se desfaz na entrada.
void Opening::light(Pen& pen, const Camera& camera, float time) {
  const float since = time - bite, deep = diveAt(time);
  if (since <= 0 || deep >= 1) return;
  const float size = camera.zoom * openingAt(time);
  const float flash = std::exp(-since / 11);
  const float haze = 0.9F * (1 - smooth((deep - 0.2F) / 0.75F));
  pen.open();
  pen.shape(outline(rimAt, camera.at, size), camera.at, {0x5e4326});
  pen.close(std::min(3.0F, 0.7F * camera.zoom), 0.95F);
  pen.open();
  pen.shape(outline(holeAt, camera.at, size, 4), camera.at, {0x0a8fd8});
  pen.close(std::min(18.0F, 7 * camera.zoom), 0.8F + flash);
  if (haze <= 0) return;
  pen.overSpare(true);
  pen.shape(outline(holeAt, camera.at, size), camera.at, {0x2cc0f2, haze});
  const float alive = 1 + (0.05F * std::sin(time * 0.09F));
  pen.glow(camera.at, 42 * size * alive, {0xe4faff, haze * 0.9F});
  pen.glow(camera.at, std::min(900.0F, 170 * size), {0x1488c8, (0.35F * haze) + (0.65F * flash)});
  pen.overSpare(false);
}

void Opening::grain(Pen& pen, const Camera& camera, const Cell& cell, float time) {
  if (cell.grain == 0 || time <= bite + 3) return;
  // Ela é funda: a luz de cima e da esquerda bate no lado de baixo e da direita.
  const float faces = (cell.away.x * 0.55F) + (cell.away.y * 0.7F);
  const float tone =
      0.3F + (0.42F * cell.flesh) + (0.34F * faces * (1 - (0.6F * cell.flesh))) + (0.14F * (cell.a - 0.5F));
  pen.letter(static_cast<char32_t>(cell.grain), camera.see(cell.at), letterSize * camera.zoom,
             {pick(pulp, tone), unit((time - bite - 3) / 6)});
}

void Opening::apple(Pen& pen, const Camera& camera, float time, float breathing) const {
  if (time <= gather) return;
  const float shine = smooth((time - bite) / 10);
  for (const Cell& cell : cells_) {
    grain(pen, camera, cell, time);
    const Mote& mote = motes_[cell.from];
    const float age = time - mote.leaves - (cell.a * 8);
    if (age <= 0) continue;
    const float part = smooth(age / (46 + (cell.b * 16)));
    Point at = camera.see(cell.at);
    float alpha = unit(age / 4), size = letterSize * camera.zoom;
    char32_t letter = part < 0.6F ? mote.letter : static_cast<char32_t>(cell.letter);
    std::uint32_t rgb = pick(ash, 0.2F + (0.75F * cell.shade) + (0.1F * (cell.a - 0.5F)));
    if (time > cell.lit) {
      const float tone = cell.shade + (0.12F * (cell.a - 0.5F)) + (0.1F * breathing);
      const float wave = std::exp(-(time - cell.lit) / 7);  // a frente do sopro passa quase branca
      rgb = mix(rgb, pick(cell.leaf ? blue : ember, tone), (time - cell.lit) / 6);
      rgb = mix(rgb, white, 0.8F * wave);
    }
    if (part < 1) {
      // No caminho, cada uma faz a sua curva.
      const float swing = std::sin(part * turn / 2) * (cell.b - 0.5F) * 150;
      const Point gone{at.x - mote.at.x, at.y - mote.at.y};
      const float length = std::max(1.0F, std::hypot(gone.x, gone.y));
      at = between(mote.at, at, part);
      at = {at.x - (gone.y / length * swing), at.y + (gone.x / length * swing)};
      size = between(creditSize, size, part);
      rgb = mix(mote.rgb, rgb, part);
    }
    const float since = time - bite - (cell.far * 0.03F);
    if (cell.bitten && since > 0) {
      // O pedaço arrancado salta na direção de quem olha, e cai.
      const float speed = (1.2F + (3 * cell.a)) * 30 * (1 - std::exp(-since / 26));
      at = {at.x + (((cell.away.x * speed) + ((cell.b - 0.5F) * since)) * camera.zoom),
            at.y + (((cell.away.y * speed) + (0.07F * since * since)) * camera.zoom)};
      size *= 1 + (unit(since / 10) * (0.5F + (1.4F * cell.b)));
      alpha = unit(1.2F - (since / (24 + (26 * cell.a))));
      rgb = mix(rgb, cell.b < 0.5F ? pulp[3] : ember[3], since / 6);
    } else if (cell.edge && since > 0) {
      rgb = mix(rgb, ember[0], shine);  // a sombra da casca em volta da mordida
    } else if (!cell.leaf && since > 0) {
      rgb = mix(rgb, blue[3], 0.5F * shine * std::exp(-cell.rim / 16));  // a luz de dentro bate na casca
    }
    if (alpha > 0) pen.letter(letter, at, size, {rgb, alpha});
  }
}

void Opening::loose(Pen& pen, const Camera& camera, float time) const {
  const float since = time - bite;
  if (since <= 0) return;
  const float out = ease(since / 46);
  for (const Bit& bit : bits_) {
    const Point at{biteAt.x + ((bit.at.x - biteAt.x) * out) + (std::sin((time * 0.02F) + (bit.a * 9)) * 1.5F),
                   biteAt.y + ((bit.at.y - biteAt.y) * out) - (std::sin(out * turn / 2) * 26 * bit.a) +
                       (std::cos((time * 0.024F) + (bit.b * 9)) * 1.5F)};
    const float alpha = unit(since / 6) * (0.4F + (0.2F * std::sin((time * 0.06F) + (bit.b * 30))));
    pen.letter(static_cast<char32_t>(bit.letter), camera.see(at), letterSize * camera.zoom,
               {mix(blue[4], 0x6f9ab4, out), alpha});
  }
}

const Overlay& Opening::over(const Overlay& game, Extent size, float time, bool portuguese) {
  overlay_ = game;
  if (time >= whole) return overlay_;
  if (language_ != static_cast<int>(portuguese)) {
    write(portuguese);
    language_ = static_cast<int>(portuguese);
  }
  const float swell = std::sin(unit((time - breath - 4) / 56) * turn / 2);
  const float breathing = swell * swell;  // enche e solta o ar uma vez
  const float deep = diveAt(time);
  const Camera camera = cameraAt(time, breathing);
  Pen pen(overlay_.orders, size, letters_);
  if (time > bite) pen.spare(outline(holeAt, camera.at, camera.zoom * openingAt(time)), camera.at);
  pen.sheet({dark});
  dust(pen, time);
  halo(pen, camera, time, breathing);
  light(pen, camera, time);
  pen.overSpare(true);
  apple(pen, camera, time, breathing);
  loose(pen, camera, time);
  if (time > name) sign(pen, "ADAM", time - name, 1 - unit(deep * 4));
  pen.overSpare(false);
  pen.vignette(0.35F * (1 - deep));
  pen.flush();
  return overlay_;
}

}  // namespace adam
