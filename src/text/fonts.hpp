#pragma once
#include "assets/image.hpp"
#include <SDL3_ttf/SDL_ttf.h>
#include <filesystem>
#include <map>
#include <string>

// Texto TTF/OTF com UTF-8 (SDL_ttf). A Noto Sans vai embutida no binário.
namespace adam::text {
struct Style {
  std::string font = "sans"; // "sans", "bold" ou arquivo .ttf/.otf de assets/
  float size = 24;           // altura do "em" em pixels
  int wrap = 0;              // largura de quebra em pixels; 0 só quebra em \n
  int align = 0;             // 0 esquerda, 1 centro, 2 direita
};
struct Metrics {
  int width = 0, height = 0, ascent = 0;
};

class Fonts {
  using Font = std::unique_ptr<TTF_Font, decltype(&TTF_CloseFont)>;
  std::map<int, Font> symbols;
  std::map<std::pair<std::string, int>, Font> fonts;
  std::filesystem::path root;
  TTF_Font *get(const Style &style);

public:
  explicit Fonts(std::filesystem::path assets);
  ~Fonts();
  Fonts(const Fonts &) = delete;
  Fonts &operator=(const Fonts &) = delete;
  Metrics measure(const Style &style, const std::string &str);
  // Glifos brancos em RGBA; vazio quando não há o que desenhar.
  SurfacePtr render(const Style &style, const std::string &str);
};
} // namespace adam::text
