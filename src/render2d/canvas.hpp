#pragma once
#include "core/lua.hpp"
#include "toolkit.hpp"
#include <SDL3/SDL.h>
#include <string>

namespace adam {
// Executa o draw.lua 2D numa VM separada, com imagens, fontes e formas.
class Canvas : draw::Backend {
  SDL_Renderer *r = nullptr;
  using Target = std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)>;
  std::map<std::string, Target> backdrops;
  bool caching = false;
  struct Pose {
    float x = 0, y = 0, zoom = 1, angle = 0, c = 1, s = 0;
    SDL_FPoint apply(SDL_FPoint p) const {
      return {x + p.x * c - p.y * s, y + p.x * s + p.y * c};
    }
  } pose;
  int depth = 0;
  std::vector<SDL_Vertex> transformed;
  static int transform(lua_State *);
  SDL_BlendMode mode = SDL_BLENDMODE_BLEND;
  static int backdrop(lua_State *);
  static int blend(lua_State *);
  static int triangles(lua_State *);
  // Tudo o que uma recarga substitui.
  std::unique_ptr<draw::Toolkit> kit;
  LuaPtr lua{nullptr, lua_close};
  std::uintptr_t upload(SDL_Surface *rgba, bool linear) override;
  void release(std::uintptr_t texture) override;
  void mesh(const draw::Mesh &mesh) override;
  void quad(const draw::Image &image, const draw::Quad &quad) override;
  void pixelText(float x, float y, const char *text, unsigned color,
                 int scale) override;
  float scale() override;
  // Registra box, circle, line, tri, sprite e os comandos do Toolkit.
  void bind(lua_State *l);
  static Canvas &self(lua_State *l);
  static int fill(lua_State *l);
  static int tri(lua_State *l);
  static int circle(lua_State *l);
  static int line(lua_State *l);
  static int sprite(lua_State *l);

public:
  void open(SDL_Renderer *renderer, const std::string &dir, const J &scene);
  // Devolve false quando o projeto não tem draw.lua.
  bool draw(const J &state);
  void reload(const std::string &dir, const J &state);
  void clear();
};
} // namespace adam
