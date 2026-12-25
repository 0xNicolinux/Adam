#pragma once
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "base/error.hpp"
#include "estado/wave.hpp"

namespace adam {

// Lê wave.luau, que devolve o corte da onda em cada idade, do mar aberto até a praia:
//   return { { vector.create(distância, altura, espuma), ... }, ... }
Result<WaveShape> readWaveShape(const std::string& file, std::string_view source);

// O nome de cada ação e as teclas que a apertam, com os nomes do SDL.
using Controls = std::map<std::string, std::vector<std::string>, std::less<>>;
// Lê controls.luau:  return { left = { "Left", "A" }, jump = { "Space" } }
Result<Controls> readControls(const std::string& file, std::string_view source);

}  // namespace adam
