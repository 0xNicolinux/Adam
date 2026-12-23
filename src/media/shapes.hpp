#pragma once
#include <SDL3/SDL.h>
#include <vector>

// Geometria 2D com borda suavizada, em cores de alfa comum (não pré-multiplicado).
namespace adam {
using Points = std::vector<SDL_FPoint>;
struct Mesh {
  std::vector<SDL_Vertex> vertices;
  std::vector<int> index;
};
// Cor lisa ou degradê linear; angle em graus, 90 vai de cima para baixo.
struct Paint {
  SDL_FColor from{1, 1, 1, 1}, to{1, 1, 1, 1};
  float angle = 90;
};
// fringe é a largura da borda suavizada; 0 desliga.
Mesh fill(Points contour, const Paint &paint, float fringe);
Mesh stroke(Points line, bool closed, float width, SDL_FColor color, float fringe);
// detail: pixels da tela por unidade, para a curva não mostrar quinas ampliada.
Points circle(float x, float y, float radius, float detail);
Points roundBox(float x, float y, float w, float h, float radius, float detail);
} // namespace adam
