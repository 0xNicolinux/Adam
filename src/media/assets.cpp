#include "assets.hpp"
#include "embedded_fonts.hpp"
#include <algorithm>
#include <cmath>
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_HDR
#define STBI_NO_STDIO
#define STBI_MAX_DIMENSIONS 8192
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "third_party/stb/stb_image.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace adam {
fs::path findAsset(const fs::path &assets, const std::string &name,
                   std::initializer_list<const char *> extensions) {
  check(!name.empty() && name.find_first_of("/\\:") == std::string::npos && name != "..",
        "use só o nome do arquivo de assets/, sem pasta: " + name);
  auto file = assets / pathOf(name);
  for (const char *extension : extensions)
    if (name.ends_with(extension))
      return fs::is_regular_file(file) ? file : fs::path();
  for (const char *extension : extensions) {
    file = assets / pathOf(name + extension);
    if (fs::is_regular_file(file))
      return file;
  }
  return {};
}
SurfacePtr readPixels(const fs::path &file) {
  const auto bytes = readFile(file);
  int w = 0, h = 0, n = 0;
  const std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
      stbi_load_from_memory(reinterpret_cast<const stbi_uc *>(bytes.data()),
                            int(bytes.size()), &w, &h, &n, 4),
      stbi_image_free);
  check(pixels != nullptr, "imagem ilegível: " + textOf(file.filename()) + ": " +
                               (stbi_failure_reason() ? stbi_failure_reason() : ""));
  const SurfacePtr view(
      SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_RGBA32, pixels.get(), w * 4));
  SurfacePtr out(view ? SDL_DuplicateSurface(view.get()) : nullptr);
  check(out != nullptr, SDL_GetError());
  return out;
}
SurfacePtr loadImage(const fs::path &file) {
  auto out = readPixels(file);
  check(SDL_PremultiplySurfaceAlpha(out.get(), false), SDL_GetError());
  return out;
}
std::vector<Uint8> inflate(const char *data, size_t size, size_t expected) {
  check(expected <= size_t(1) << 28, "arquivo comprimido grande demais");
  std::vector<Uint8> out(expected);
  const int got = stbi_zlib_decode_buffer(reinterpret_cast<char *>(out.data()), int(expected), data, int(size));
  check(got == int(expected), "arquivo comprimido cortado");
  return out;
}
std::vector<float> readHdr(const fs::path &file, int &w, int &h) {
  const auto bytes = readFile(file);
  int n = 0;
  const std::unique_ptr<float, decltype(&stbi_image_free)> pixels(
      stbi_loadf_from_memory(reinterpret_cast<const stbi_uc *>(bytes.data()), int(bytes.size()), &w,
                             &h, &n, 3),
      stbi_image_free);
  check(pixels != nullptr, "HDRI ilegível: " + textOf(file.filename()));
  return {pixels.get(), pixels.get() + size_t(w) * size_t(h) * 3};
}

Fonts::Fonts(fs::path where) : assets(std::move(where)) {
  check(TTF_Init(), SDL_GetError());
}
Fonts::~Fonts() {
  faces.clear();
  TTF_Quit();
}
TTF_Font *Fonts::get(const TextStyle &style) {
  // Tamanho em quartos de pixel, para a chave ser estável.
  const int quarters = int(std::lround(std::clamp(style.size, 4.f, 600.f) * 4));
  const float size = float(quarters) / 4;
  const std::pair key{style.font, quarters};
  if (const auto found = faces.find(key); found != faces.end())
    return found->second.font.get();
  if (faces.size() >= 64)
    faces.clear();
  auto embedded = [&](const void *data, size_t bytes) {
    return Font(TTF_OpenFontIO(SDL_IOFromConstMem(data, bytes), true, size), TTF_CloseFont);
  };
  Face face{embedded(arrows, sizeof arrows), Font(nullptr, TTF_CloseFont)};
  if (style.font == "sans")
    face.font = embedded(sans, sizeof sans);
  else if (style.font == "bold")
    face.font = embedded(bold, sizeof bold);
  else {
    const auto file = findAsset(assets, style.font, {".ttf", ".otf"});
    check(!file.empty(), "fonte não encontrada em assets/: " + style.font);
    face.font.reset(TTF_OpenFont(textOf(file).c_str(), size));
  }
  check(face.font && face.fallback, "fonte ilegível: " + style.font + ": " + SDL_GetError());
  TTF_AddFallbackFont(face.font.get(), face.fallback.get());
  return faces.emplace(key, std::move(face)).first->second.font.get();
}
TextMetrics Fonts::measure(const TextStyle &style, const std::string &text) {
  auto *font = get(style);
  TextMetrics m{0, TTF_GetFontHeight(font), TTF_GetFontAscent(font)};
  if (!text.empty())
    check(TTF_GetStringSizeWrapped(font, text.c_str(), text.size(), style.wrap, &m.width,
                                   &m.height),
          SDL_GetError());
  return m;
}
SurfacePtr Fonts::render(const TextStyle &style, const std::string &text) {
  if (text.find_first_not_of(" \n\t") == std::string::npos)
    return nullptr;
  auto *font = get(style);
  constexpr TTF_HorizontalAlignment aligns[] = {
      TTF_HORIZONTAL_ALIGN_LEFT, TTF_HORIZONTAL_ALIGN_CENTER, TTF_HORIZONTAL_ALIGN_RIGHT};
  TTF_SetFontWrapAlignment(font, aligns[style.align]);
  const SurfacePtr raw(TTF_RenderText_Blended_Wrapped(font, text.c_str(), text.size(),
                                                      {255, 255, 255, 255}, style.wrap));
  check(raw != nullptr, SDL_GetError());
  SurfacePtr out(SDL_ConvertSurface(raw.get(), SDL_PIXELFORMAT_RGBA32));
  check(out && SDL_PremultiplySurfaceAlpha(out.get(), false), SDL_GetError());
  return out;
}
} // namespace adam
