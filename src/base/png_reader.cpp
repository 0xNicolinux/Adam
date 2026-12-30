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

namespace {

Result<Image> decode(std::span<const std::byte> file, unsigned bits) {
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
  state.info_raw.bitdepth = bits;
  state.decoder.zlibsettings.max_output_size =
      (std::size_t{image.extent.width} * 8 + 1) * image.extent.height + 1024;
  code = lodepng::decode(image.rgba, image.extent.width, image.extent.height, state, bytes, file.size());
  if (code != 0) return std::unexpected(Error{std::format("PNG estragado ({})", lodepng_error_text(code))});
  return image;
}

}  // namespace

Result<Image> readPng(std::span<const std::byte> file) { return decode(file, 8); }

Result<Heights> readHeights(std::span<const std::byte> file) {
  const auto wide = decode(file, 16);
  if (!wide) return std::unexpected(wide.error());
  Heights out{.extent = wide->extent, .values = {}};
  out.values.reserve(wide->rgba.size() / 8);
  for (std::size_t i = 0; i < wide->rgba.size(); i += 8) {
    out.values.push_back(static_cast<float>((wide->rgba[i] * 256) + wide->rgba[i + 1]) / 65535);
  }
  return out;
}

}  // namespace adam
