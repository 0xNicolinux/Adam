#pragma once
#include <cstdint>
#include <vector>

#include "base/error.hpp"
#include "estado/wave.hpp"
#include "gpu/gpu.hpp"
#include "gpu/types.hpp"
#include "render/frame_data.hpp"
#include "render/scene.hpp"

namespace adam {

// O que o desenho mede no corte, em uma grade de idades por pontos. As regras não usam nada disto.
struct WaveTraits {
  struct Point {
    float thickness = 0;  // metros de água atrás da superfície
    float open = 1;       // parte do céu à vista: perto de 0 no fundo do tubo
    float along = 0;      // comprimento da água; na praia é igual à distância do corte
    float lip = 0;        // quanto faz parte da ponta do lábio, que se desfia
  };
  std::uint32_t ages = 0, points = 0;
  std::vector<Point> list;
};
[[nodiscard]] WaveTraits measure(const WaveShape& shape);

// A malha do mar, criada uma vez. A forma de cada quadro é calculada na placa.
class WaterMesh {
 public:
  static Result<WaterMesh> make(Gpu& gpu, const WaveShape& shape);
  Result<void> release(Gpu& gpu) const;
  // Preenche a parte da água de input.
  [[nodiscard]] Result<void> place(const Scene& scene, FrameInput& input) const;

 private:
  WaterData data_;
  WaterBuffers buffers_;
  WaveShape shape_;
};

// Põe as ondas do quadro anterior na ordem das de agora. A que nasceu neste quadro estava onde está.
void alignWaves(const WaterInput& now, WaterInput& past);

}  // namespace adam
