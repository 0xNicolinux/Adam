#include "app/picture.hpp"

#include <expected>
#include <memory>
#include <string>
#include <utility>

#include "app/files.hpp"
#include "app/options.hpp"
#include "base/error.hpp"
#include "base/image.hpp"
#include "base/png.hpp"
#include "estado/wave.hpp"
#include "estado/world.hpp"
#include "gpu/gpu.hpp"
#include "plataforma/window.hpp"
#include "render/renderer.hpp"

namespace adam {

Result<Picture> Picture::open(const Options& options, const WaveShape* wave, const Window* window) {
  auto opened = Gpu::open({.window = window, .validate = options.validate});
  if (!opened) return std::unexpected(opened.error());
  auto gpu = std::make_unique<Gpu>(*std::move(opened));
  auto renderer = Renderer::open(
      *gpu, [folder = pathOf(options.game)](const std::string& name) { return readAsset(folder, name); },
      wave);
  if (!renderer) return std::unexpected(renderer.error());
  const Show show = options.show == "shadows"    ? Show::shadows
                    : options.show == "shapes"   ? Show::shapes
                    : options.show == "surfaces" ? Show::surfaces
                                                 : Show::tones;
  return Picture(std::move(gpu), *std::move(renderer),
                 {.show = show, .scale = static_cast<float>(options.scale) / 100});
}

Result<void> Picture::save(const World& world, Extent size, const std::string& file) {
  Image image;
  how_.part = 1;
  if (auto done = renderer_.draw(world, size, how_, &image); !done) return done;
  const auto png = writePng(image);
  if (!png) return std::unexpected(png.error());
  return writeFile(pathOf(file), file, *png);
}

}  // namespace adam
