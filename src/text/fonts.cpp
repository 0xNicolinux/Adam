#include "fonts.hpp"
#include "assets/names.hpp"
#include "embedded_fonts.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace adam::text {
namespace {
[[noreturn]] void fail(const std::string &what) {
  throw std::runtime_error(what);
}
} // namespace

Fonts::Fonts(std::filesystem::path assets) : root(std::move(assets)) {
  if (!TTF_Init())
    fail(SDL_GetError());
}
Fonts::~Fonts() {
  fonts.clear();
  symbols.clear();
  TTF_Quit();
}
TTF_Font *Fonts::get(const Style &s) {
  // Tamanho em quartos de pixel, para a chave ser estável.
  int size = int(std::lround(std::clamp(s.size, 4.f, 600.f) * 4));
  auto key = std::pair{s.font, size};
  if (auto found = fonts.find(key); found != fonts.end())
    return found->second.get();
  if (fonts.size() >= 64) {
    fonts.clear();
    symbols.clear();
  }
  TTF_Font *font = nullptr;
  if (s.font == "sans")
    font =
        TTF_OpenFontIO(SDL_IOFromConstMem(sans, sizeof sans), true, size / 4.f);
  else if (s.font == "bold")
    font =
        TTF_OpenFontIO(SDL_IOFromConstMem(bold, sizeof bold), true, size / 4.f);
  else {
    if (!plainName(s.font) ||
        !(s.font.ends_with(".ttf") || s.font.ends_with(".otf")))
      fail("invalid font: " + s.font);
    font = TTF_OpenFont((root / s.font).string().c_str(), size / 4.f);
  }
  if (!font)
    fail("failed loading font " + s.font + ": " + SDL_GetError());
  if (s.font == "sans" || s.font == "bold") {
    auto it = symbols.find(size);
    if (it == symbols.end())
      it = symbols
               .emplace(size, Font(TTF_OpenFontIO(SDL_IOFromConstMem(
                                                      arrows, sizeof arrows),
                                                  true, size / 4.f),
                                   TTF_CloseFont))
               .first;
    if (!it->second || !TTF_AddFallbackFont(font, it->second.get())) {
      TTF_CloseFont(font);
      fail(SDL_GetError());
    }
  }
  fonts.emplace(key, Font(font, TTF_CloseFont));
  return font;
}
Metrics Fonts::measure(const Style &s, const std::string &str) {
  auto *font = get(s);
  Metrics m{0, TTF_GetFontHeight(font), TTF_GetFontAscent(font)};
  if (!str.empty() && !TTF_GetStringSizeWrapped(font, str.c_str(), str.size(),
                                                s.wrap, &m.width, &m.height))
    fail(SDL_GetError());
  return m;
}
SurfacePtr Fonts::render(const Style &s, const std::string &str) {
  SurfacePtr out(nullptr, SDL_DestroySurface);
  if (str.find_first_not_of(" \n\t") == std::string::npos)
    return out;
  auto *font = get(s);
  TTF_SetFontWrapAlignment(font, s.align == 1   ? TTF_HORIZONTAL_ALIGN_CENTER
                                 : s.align == 2 ? TTF_HORIZONTAL_ALIGN_RIGHT
                                                : TTF_HORIZONTAL_ALIGN_LEFT);
  SurfacePtr raw(TTF_RenderText_Blended_Wrapped(font, str.c_str(), str.size(),
                                                {255, 255, 255, 255}, s.wrap),
                 SDL_DestroySurface);
  if (!raw)
    fail(SDL_GetError());
  out.reset(SDL_ConvertSurface(raw.get(), SDL_PIXELFORMAT_RGBA32));
  return out;
}
} // namespace adam::text
