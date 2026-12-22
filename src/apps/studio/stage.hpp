#pragma once
#include "core/game.hpp"
#include "editor/viewport.hpp"
#include "render3d/canvas.hpp"
#include <memory>
#include <optional>

namespace adam::studio {
// O que o studio mostra: uma partida com draw.lua (canvas) ou uma cena de
// modelos (editor), que também serve a partidas sem renderer "lua".
class Stage {
public:
  // A ordem importa: o display é o último a ser destruído.
  std::unique_ptr<three::Display> display;
  std::unique_ptr<Game> game;
  std::unique_ptr<three::Canvas3D> canvas;
  std::unique_ptr<editor::SceneDocument> document;
  editor::SceneViewport viewport;
  bool ui = true;

  Stage() = default;
  // Desenha um quadro. A janela nasce no primeiro, oculta se hidden.
  void draw(bool hidden);
  // Desenha oculto e grava o PNG.
  void capture(const std::string &path);
};
} // namespace adam::studio
