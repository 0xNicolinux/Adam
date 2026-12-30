// Lê PNGs estragados. Qualquer acesso errado à memória derruba o teste.
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>
#include <vector>

#include "base/image.hpp"
#include "base/png.hpp"

namespace {

std::vector<std::byte> goodFile() {
  adam::Image image{.extent = {.width = 5, .height = 4}, .rgba = {}};
  for (std::uint8_t i = 0; i < 80; ++i) image.rgba.push_back(static_cast<std::uint8_t>(i * 7));
  return *adam::writePng(image);
}

void use(std::span<const std::byte> file) {
  const auto image = adam::readPng(file);
  if (image && image->rgba.size() != std::size_t{image->extent.width} * image->extent.height * 4)
    std::abort();
  const auto heights = adam::readHeights(file);
  if (heights && heights->values.size() != std::size_t{heights->extent.width} * heights->extent.height)
    std::abort();
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  static const std::vector<std::byte> good = goodFile();
  const std::span<const std::uint8_t> input(data, size);
  use(std::as_bytes(input));
  // Trocas em um arquivo bom: onde e o novo valor.
  std::vector<std::byte> file = good;
  for (std::size_t i = 0; i + 1 < size; i += 2) {
    file[input[i] % file.size()] = static_cast<std::byte>(input[i + 1]);
  }
  use(file);
  return 0;
}
