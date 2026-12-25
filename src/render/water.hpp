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
    float unused = 0;
  };
  std::uint32_t ages = 0, points = 0;
  std::vector<Point> list;
};
[[nodiscard]] WaveTraits measure(const WaveShape& shape);

// A malha do mar, criada uma vez. A forma de cada quadro é calculada na placa.
class WaterMesh {
 public:
  static Result<WaterMesh> make(Gpu& gpu, const WaveShape& shape);
  // Preenche a parte da água de input.
  void place(const Scene& scene, const Sea& sea, FrameInput& input) const;

 private:
  WaterData data_;
  WaterBuffers buffers_;
};

}  // namespace adam
