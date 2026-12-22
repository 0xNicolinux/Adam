#pragma once
#include "document.hpp"
#include "render3d/display.hpp"
#include "viewport.hpp"
#include <functional>

namespace adam::editor {
// Laço interativo do editor: mouse, teclado e voo com a câmera.
// redraw desenha o quadro no estado atual, com ou sem a interface.
void interact(SceneDocument &doc, three::Display &display,
              const std::filesystem::path &path, bool &ui,
              const std::function<void()> &redraw);
} // namespace adam::editor
