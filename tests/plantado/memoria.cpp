// Erro de propósito: lê fora da memória reservada, e o preset "memoria" precisa acusar.
#include <cstddef>
#include <memory>

int main(int argc, char** /*argv*/) {
  const auto values = std::make_unique<int[]>(4);
  return values.get()[static_cast<std::size_t>(argc) + 3];
}
