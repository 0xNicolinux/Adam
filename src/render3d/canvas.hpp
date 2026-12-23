#pragma once
#include "assets/model.hpp"
#include "core/lua.hpp"
#include "display.hpp"
#include "hud.hpp"
#include "light.hpp"
#include "texture.hpp"
#include <filesystem>
#include <map>

namespace adam::three {
// Executa draw.lua numa VM separada. A tela lógica é 960 x 540 em 16:9.
class Canvas3D {
public:
  struct Assets {
    std::map<std::string, models::Model> models;
    TextureCache textures;
    std::map<std::string, unsigned> programs;
    std::filesystem::path root;
    // Luz, sombras e gfx.alpha do quadro.
    Lighting lighting;
    int depth = 0;
    bool additive = false;
    std::map<std::string, unsigned> meshes;
    size_t vertices = 0;
    unsigned bloomTexture = 0;
    // Texto, imagens e formas; o Hud precisa viver mais que o Toolkit.
    Hud hud;
    std::unique_ptr<draw::Toolkit> kit;
  };
  struct View {
    int x, y, w, h;
  };
  explicit Canvas3D(const std::string &folder);
  ~Canvas3D();
  void draw(Display &display, const J &state);
  // Maior retângulo 16:9 centrado na janela, em pixels.
  static View fit(SDL_Window *window);
  // Converte uma posição da janela para a tela lógica.
  static void pointer(SDL_Window *window, float &x, float &y);

private:
  LuaPtr vm;
  Assets assets;
  // Luz do quadro anterior: decide o passo de sombra.
  Light previous;
  void pass(Display &display, const J &state, const View &view);
};
} // namespace adam::three
