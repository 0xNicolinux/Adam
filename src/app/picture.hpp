#pragma once
#include <memory>
#include <string>
#include <utility>

#include "app/options.hpp"
#include "base/error.hpp"
#include "base/image.hpp"
#include "estado/wave.hpp"
#include "estado/world.hpp"
#include "gpu/gpu.hpp"
#include "plataforma/window.hpp"
#include "render/renderer.hpp"

namespace adam {

// A placa e o desenho de um jogo, com ou sem janela. A captura e a janela passam por aqui.
class Picture {
 public:
  // A onda, se houver, precisa durar mais que o desenho.
  static Result<Picture> open(const Options& options, const WaveShape* wave, const Window* window);

  // part: em que ponto entre o passo anterior, 0, e o mais novo, 1.
  Result<void> draw(const World& world, Extent size, float part = 1) {
    how_.part = part;
    return renderer_.draw(world, size, how_);
  }
  // Desenha e grava o que foi mostrado.
  Result<void> save(const World& world, Extent size, const std::string& file);

 private:
  Picture(std::unique_ptr<Gpu> gpu, Renderer renderer, DrawOptions how)
      : gpu_(std::move(gpu)), renderer_(std::move(renderer)), how_(how) {}

  std::unique_ptr<Gpu> gpu_;  // o renderer guarda o endereço
  Renderer renderer_;
  DrawOptions how_;
};

}  // namespace adam
