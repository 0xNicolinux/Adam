// Os efeitos do RCSS, como filter: blur(4dp) e decorator: linear-gradient(...). As contas são as da
// especificação da web: https://www.w3.org/TR/filter-effects-1/
#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/DecorationTypes.h>
#include <RmlUi/Core/Types.h>
#include <RmlUi/Core/Variant.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <format>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>

#include "interface/painter.hpp"
#include "render/overlay.hpp"

namespace adam {
namespace {

using Matrix = std::array<std::array<float, 4>, 4>;

// Multiplica a cor e soma um tom.
Matrix scaled(float by, float plus = 0) {
  return {{{by, 0, 0, plus}, {0, by, 0, plus}, {0, 0, by, plus}, {0, 0, 0, 1}}};
}

// Mistura a cor com a que a matriz daria: 0 não muda nada.
Matrix toward(const std::array<std::array<float, 3>, 3>& goal, float amount) {
  Matrix out{};
  for (std::size_t row = 0; row < 3; ++row) {
    for (std::size_t column = 0; column < 3; ++column) {
      out.at(row).at(column) = (goal.at(row).at(column) * amount) + (row == column ? 1 - amount : 0);
    }
  }
  out[3][3] = 1;
  return out;
}

constexpr std::array<float, 3> gray = {0.2126F, 0.7152F, 0.0722F};
constexpr std::array<std::array<float, 3>, 3> grays = {gray, gray, gray};

Matrix hueTurned(float angle) {
  const float s = std::sin(angle);
  const float c = std::cos(angle);
  return {{{0.213F + (0.787F * c) - (0.213F * s), 0.715F - (0.715F * c) - (0.715F * s),
            0.072F - (0.072F * c) + (0.928F * s), 0},
           {0.213F - (0.213F * c) + (0.143F * s), 0.715F + (0.285F * c) + (0.140F * s),
            0.072F - (0.072F * c) - (0.283F * s), 0},
           {0.213F - (0.213F * c) - (0.787F * s), 0.715F - (0.715F * c) + (0.715F * s),
            0.072F + (0.928F * c) + (0.072F * s), 0},
           {0, 0, 0, 1}}};
}

std::optional<Matrix> colorsOf(std::string_view name, float value) {
  constexpr std::array<std::array<float, 3>, 3> sepia = {
      {{0.393F, 0.769F, 0.189F}, {0.349F, 0.686F, 0.168F}, {0.272F, 0.534F, 0.131F}}};
  if (name == "opacity")
    return Matrix{{{value, 0, 0, 0}, {0, value, 0, 0}, {0, 0, value, 0}, {0, 0, 0, value}}};
  if (name == "brightness") return scaled(value);
  if (name == "contrast") return scaled(value, 0.5F - (0.5F * value));
  if (name == "invert") return scaled(1 - (2 * std::clamp(value, 0.0F, 1.0F)), std::clamp(value, 0.0F, 1.0F));
  if (name == "grayscale") return toward(grays, value);
  if (name == "sepia") return toward(sepia, value);
  if (name == "saturate") return toward(grays, 1 - value);
  if (name == "hue-rotate") return hueTurned(value);
  return std::nullopt;
}

// O RmlUi sempre manda cada valor com o mesmo tipo.
template <class T>
T valueOf(const Rml::Dictionary& values, const Rml::String& name, T otherwise) {
  const auto found = values.find(name);
  return found == values.end() ? otherwise : found->second.GetReference<T>();
}

template <class Color>
std::array<float, 4> floats(const Color& color) {
  return {static_cast<float>(color.red) / 255, static_cast<float>(color.green) / 255,
          static_cast<float>(color.blue) / 255, static_cast<float>(color.alpha) / 255};
}

}  // namespace

Rml::CompiledFilterHandle Painter::CompileFilter(const Rml::String& name, const Rml::Dictionary& values) {
  if (name == "blur") {
    return filters_.add({.kind = OverlayFilter::Kind::blur, .blur = valueOf(values, "sigma", 1.0F)});
  }
  if (name == "drop-shadow") {
    const auto shift = valueOf(values, "offset", Rml::Vector2f(0));
    return filters_.add({.kind = OverlayFilter::Kind::shadow,
                         .blur = valueOf(values, "sigma", 0.0F),
                         .shift = {shift.x, shift.y},
                         .color = floats(valueOf(values, "color", Rml::Colourb()).ToPremultiplied())});
  }
  if (const auto matrix = colorsOf(name, valueOf(values, "value", 1.0F))) {
    return filters_.add({.kind = OverlayFilter::Kind::colors, .matrix = *matrix});
  }
  fail({std::format("a interface não tem o filtro {}", name)});
  return 0;
}

Rml::CompiledShaderHandle Painter::CompileShader(const Rml::String& name, const Rml::Dictionary& values) {
  auto out = std::make_shared<OverlayGradient>();
  Rml::Vector2f from;
  Rml::Vector2f along;
  if (name == "linear-gradient") {
    from = valueOf(values, "p0", Rml::Vector2f(0));
    along = valueOf(values, "p1", Rml::Vector2f(0)) - from;
  } else if (name == "radial-gradient") {
    out->kind = OverlayGradient::Kind::radial;
    from = valueOf(values, "center", Rml::Vector2f(0));
    along = Rml::Vector2f(1) / valueOf(values, "radius", Rml::Vector2f(1));
  } else if (name == "conic-gradient") {
    out->kind = OverlayGradient::Kind::conic;
    from = valueOf(values, "center", Rml::Vector2f(0));
    const float angle = valueOf(values, "angle", 0.0F);
    along = {std::cos(angle), std::sin(angle)};
  } else {
    fail({std::format("a interface não tem o efeito {}", name)});
    return 0;
  }
  out->from = {from.x, from.y};
  out->along = {along.x, along.y};
  out->repeats = valueOf(values, "repeating", false) ? 1 : 0;
  const auto stops = values.find("color_stop_list");
  if (stops == values.end()) return 0;
  for (const Rml::ColorStop& stop : stops->second.GetReference<Rml::ColorStopList>()) {
    if (out->count == OverlayGradient::maxStops) {
      fail({"um degradê tem no máximo 16 cores"});
      return 0;
    }
    out->stops.at(out->count++) = {.color = floats(stop.color), .place = stop.position.number};
  }
  return gradients_.add(std::move(out));
}

}  // namespace adam
