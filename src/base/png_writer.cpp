#include <lodepng.h>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <span>
#include <vector>

#include "base/error.hpp"
#include "base/image.hpp"
#include "base/png.hpp"

namespace adam {

Result<std::vector<std::byte>> writePng(const Image& image, bool raw) {
  std::vector<std::uint8_t> file;
  // Sempre com quatro canais. Por padrão ele escolhe paleta ou cinza conforme a imagem.
  lodepng::State state;
  state.encoder.auto_convert = 0;
  // Busca curta por repetições: várias vezes mais rápido, por um arquivo um pouco maior.
  state.encoder.zlibsettings.windowsize = 512;
  state.encoder.zlibsettings.nicematch = 16;
  state.encoder.zlibsettings.lazymatching = 0;
  if (raw) {
    state.encoder.filter_strategy = LFS_ZERO;
    state.encoder.zlibsettings.use_lz77 = 0;
    state.encoder.zlibsettings.btype = 0;
  }
  const unsigned code = lodepng::encode(file, image.rgba, image.extent.width, image.extent.height, state);
  if (code != 0) {
    return std::unexpected(Error{std::format("não consegui montar o PNG ({})", lodepng_error_text(code))});
  }
  const auto bytes = std::as_bytes(std::span(file));
  return std::vector<std::byte>(bytes.begin(), bytes.end());
}

}  // namespace adam
