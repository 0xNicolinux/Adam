#pragma once
#include "core/lua.hpp"
#include "shapes.hpp"
#include "text/fonts.hpp"
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>

// Comandos de texto, imagem e forma comuns ao draw.lua 2D e ao HUD 3D.
namespace adam::draw {
struct Image {
  std::uintptr_t handle = 0;
  int w = 0, h = 0;
  bool linear = true;
};
struct Quad {
  SDL_FRect area{}; // unidades lógicas
  SDL_FRect source{}; // pixels da imagem
  SDL_FColor tint{1, 1, 1, 1};
  double angle = 0; // graus, horário, em torno do centro
  bool flip = false;
};
// Cada renderizador implementa só o envio para a tela.
struct Backend {
  virtual std::uintptr_t upload(SDL_Surface *rgba, bool linear) = 0;
  virtual void release(std::uintptr_t texture) = 0;
  virtual void mesh(const Mesh &mesh) = 0;
  virtual void quad(const Image &image, const Quad &quad) = 0;
  // Fonte de blocos de 8 px da chamada text(x,y,texto,cor,escala).
  virtual void pixelText(float x, float y, const char *text, unsigned color,
                         int scale) = 0;
  // Pixels por unidade lógica.
  virtual float scale() = 0;
  virtual ~Backend() = default;
};

class Toolkit {
public:
  // root é a pasta do projeto; o backend precisa viver mais que o Toolkit.
  Toolkit(Backend &backend, std::filesystem::path root);
  // Lê filter, antialias e assets da cena e descarta texto antigo.
  void frame(const J &state);
  // Registra os comandos na tabela do topo da pilha.
  void bind(lua_State *l);
  // Libera texturas e fontes. Sem chamar, o dono do contexto as descarta.
  void release();
  // Imagem de assets/ por chave de scene.assets ou nome de arquivo.
  const Image &image(const std::string &name, bool linear);
  const Image &image(const std::string &name) { return image(name, linear); }
  // Imagem declarada em scene.assets e carregada por preload().
  const Image *declared(const std::string &key);
  void preload(const J &scene);
  bool smooth() const { return antialias; }
  float fringe() { return antialias ? 1 / backend.scale() : 0; }
  void drawText(float x, float y, const std::string &str, unsigned color,
                lua_State *l, int options);
  // Mede em unidades lógicas, com o estilo da tabela em options.
  void measure(lua_State *l, const std::string &str, int options);

  Backend &backend;

private:
  struct Cached {
    Image image;
    unsigned long used = 0;
  };
  std::filesystem::path root;
  std::unique_ptr<text::Fonts> fonts;
  std::map<std::string, Cached> texts;
  std::map<std::pair<std::string, bool>, Image> images;
  std::map<std::string, std::string> assets;
  bool linear = true, antialias = true;
  unsigned long count = 0;
  text::Fonts &font();
};

SDL_FColor color(lua_State *l, int colorAt, int alphaAt = 0);
} // namespace adam::draw
