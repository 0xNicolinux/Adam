#pragma once
#include "document.hpp"
#include "render3d/display.hpp"
#include "render3d/texture.hpp"

namespace adam::editor {
// Desenha um SceneDocument. Destrua antes do Display, que é dono do contexto.
struct SceneViewport {
  three::TextureCache textures;
  bool outlines = true;
  ~SceneViewport() { textures.clear(); }
  // ui mostra grade, contorno da seleção e painel do editor.
  void render(SceneDocument &doc, three::Display &d, bool ui);
};
} // namespace adam::editor
