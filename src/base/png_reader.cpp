#include <lodepng.h>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <span>

#include "base/error.hpp"
#include "base/image.hpp"
#include "base/png.hpp"

namespace adam {

Result<Image> readPng(std::span<const std::byte> file) {
  const auto* const bytes = reinterpret_cast<const std::uint8_t*>(file.data());
  Image image;
  // O tamanho vem antes: um arquivo pequeno pode pedir uma imagem que não cabe na memória.
  lodepng::State state;
  unsigned code = lodepng_inspect(&image.extent.width, &image.extent.height, &state, bytes, file.size());
  if (code != 0) {
    return std::unexpected(Error{std::format("não é um PNG válido ({})", lodepng_error_text(code))});
  }
  if (image.extent.width > maxImageSide || image.extent.height > maxImageSide) {
    return std::unexpected(Error{std::format("a imagem tem {}x{}; o máximo é {} de lado", image.extent.width,
                                             image.extent.height, maxImageSide)});
  }
  state.decoder.zlibsettings.max_output_size =
      (std::size_t{image.extent.width} * 8 + 1) * image.extent.height + 1024;
  code = lodepng::decode(image.rgba, image.extent.width, image.extent.height, state, bytes, file.size());
  if (code != 0) return std::unexpected(Error{std::format("PNG estragado ({})", lodepng_error_text(code))});
  return image;
}

}  // namespace adam
