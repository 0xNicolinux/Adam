#pragma once
#include <SDL3/SDL.h>
#include <vector>

// Geometria 2D compartilhada entre o SDL_Renderer e o HUD em OpenGL.
namespace adam::draw {
struct Mesh {
  std::vector<SDL_Vertex> vertices;
  std::vector<int> index;
};
// Cor lisa ou degradê linear; angle em graus, 90 vai de cima para baixo.
struct Paint {
  SDL_FColor from{1, 1, 1, 1}, to{1, 1, 1, 1};
  float angle = 90;
};
using Points = std::vector<SDL_FPoint>;

// fringe é a largura da borda suavizada em unidades lógicas; 0 desliga.
Mesh fill(Points contour, const Paint &paint, float fringe);
Mesh stroke(Points line, bool closed, float width, SDL_FColor color,
            float fringe);
Points circle(float x, float y, float radius);
Points roundBox(float x, float y, float w, float h, float radius);
} // namespace adam::draw
