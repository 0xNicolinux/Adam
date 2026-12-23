#pragma once
#include "core/json.hpp"
#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>
#include <map>
#include <memory>
#include <vector>

// Arquivos de assets/ e fontes. As imagens saem com alfa pré-multiplicado, que é o que o
// Canvas mistura: sem borda escura na redução e com "multiply" exato.
namespace adam {
struct SurfaceFree {
  void operator()(SDL_Surface *s) const { SDL_DestroySurface(s); }
};
using SurfacePtr = std::unique_ptr<SDL_Surface, SurfaceFree>;

// Acha em assets/ o arquivo pelo nome, com ou sem a extensão ("moeda" ou "moeda.png").
// Nomes com pasta são recusados. Devolve caminho vazio se não existir.
fs::path findAsset(const fs::path &assets, const std::string &name,
                   std::initializer_list<const char *> extensions);
SurfacePtr loadImage(const fs::path &file);
SurfacePtr readPixels(const fs::path &file); // RGBA de 8 bits, como está no arquivo
std::vector<Uint8> inflate(const char *data, size_t size, size_t expected); // zlib
std::vector<float> readHdr(const fs::path &file, int &w, int &h); // RGB em ponto flutuante

struct TextStyle {
  std::string font = "sans"; // "sans", "bold" ou um .ttf/.otf de assets/
  float size = 24;           // pixels da tela
  int wrap = 0;              // largura de quebra; 0 só quebra em \n
  int align = 0;             // 0 esquerda, 1 centro, 2 direita
};
struct TextMetrics {
  int width = 0, height = 0, ascent = 0;
};
class Fonts {
  using Font = std::unique_ptr<TTF_Font, decltype(&TTF_CloseFont)>;
  struct Face {
    Font fallback, font; // o fallback precisa viver mais que a fonte
  };
  fs::path assets;
  std::map<std::pair<std::string, int>, Face> faces;
  TTF_Font *get(const TextStyle &style);

public:
  explicit Fonts(fs::path assets);
  ~Fonts();
  Fonts(const Fonts &) = delete;
  Fonts &operator=(const Fonts &) = delete;
  TextMetrics measure(const TextStyle &style, const std::string &text);
  // Glifos brancos; vazio quando não há o que desenhar.
  SurfacePtr render(const TextStyle &style, const std::string &text);
};
} // namespace adam
