#include "jogo/model_reader.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "glb.hpp"

// Ao acaso quase nenhum arquivo passaria da primeira linha: o sorteio estraga um que é bom, de três em
// três bytes, os dois do lugar e o do valor. O que sobra vai cru.
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  static const std::string good = armGlb();
  std::string file = good;
  for (std::size_t i = 0; i + 2 < size; i += 3) {
    file.at(((std::size_t{data[i]} << 8U) | data[i + 1]) % file.size()) = static_cast<char>(data[i + 2]);
  }
  const bool broken = adam::readModel(file).has_value();
  const bool raw = adam::readModel({reinterpret_cast<const char*>(data), size}).has_value();
  // O sorteio cru nunca é um modelo inteiro.
  return broken && raw ? -1 : 0;
}
