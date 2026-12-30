#include "app/picture.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <expected>
#include <format>
#include <memory>
#include <optional>
#include <ratio>
#include <string>
#include <utility>
#include <vector>

#include "app/files.hpp"
#include "app/folder.hpp"
#include "app/opening.hpp"
#include "app/options.hpp"
#include "app/shaders.hpp"
#include "app/stash.hpp"
#include "base/asset.hpp"
#include "base/error.hpp"
#include "base/image.hpp"
#include "base/meter.hpp"
#include "base/png.hpp"
#include "estado/model.hpp"
#include "estado/services.hpp"
#include "estado/wave.hpp"
#include "estado/world.hpp"
#include "gpu/gpu.hpp"
#include "gpu/types.hpp"
#include "interface/interface.hpp"
#include "jogo/controls.hpp"
#include "jogo/figures.hpp"
#include "jogo/game.hpp"
#include "jogo/library.hpp"
#include "plataforma/window.hpp"
#include "render/assets.hpp"
#include "render/customs.hpp"
#include "render/preparer.hpp"
#include "render/quality.hpp"
#include "render/renderer.hpp"

namespace adam {

Result<Picture> Picture::open(const Options& options, Folder& folder, const WaveShape* wave,
                              const Window* window, Interface::Hands hands) {
  // Com fita ou fim marcado, a imagem precisa ser sempre a mesma.
  const bool live = window != nullptr && !options.steps && options.tape.empty();
  const bool paced = options.paced || (live && !options.scale);
  auto opened = Gpu::open(
      {.window = window,
       .times = options.times || live || paced || !options.trace.empty() || !options.inspect.empty(),
       .validate = options.validate,
       .rays = options.rays});
  if (!opened) return std::unexpected(opened.error());
  auto gpu = std::make_unique<Gpu>(*std::move(opened));
  const ReadAsset read = [from = &folder](const std::string& name) { return from->read(name); };
  auto figures = std::make_unique<Figures>(folder.library());
  const FindModel find = [from = &folder.library()](const std::string& name) -> Result<const ModelFile*> {
    if (!Library::isFile(name)) return nullptr;
    return from->model(name);
  };
  auto renderer = Renderer::open(*gpu, Assets(*gpu, read, find, stashFor(folder, "images")),
                                 Customs(*gpu, shaderMaker(folder)), wave);
  if (!renderer) return std::unexpected(renderer.error());
  if (options.memory > 0) renderer->limit(static_cast<std::size_t>(options.memory) << 20U);
  const Show show = options.show == "shadows"     ? Show::shadows
                    : options.show == "occlusion" ? Show::occlusion
                    : options.show == "bounce"    ? Show::bounce
                    : options.show == "mirrors"   ? Show::mirrors
                    : options.show == "shapes"    ? Show::shapes
                    : options.show == "surfaces"  ? Show::surfaces
                                                  : Show::tones;
  auto screens = Interface::open(read, std::move(hands));
  if (!screens) return std::unexpected(screens.error());
  return Picture(std::move(gpu), std::move(figures), *std::move(renderer), *std::move(screens),
                 {.show = show}, folder, window != nullptr, paced, options.scale);
}

Result<void> Picture::renew(const std::string& name) {
  if (name.starts_with("texts/")) {
    spoken_.reset();
    return {};
  }
  if (Library::isFile(name)) figures_->restart();
  if (auto done = renderer_.renew(name); !done) return done;
  return screens_->renew(name);
}

Result<void> Picture::follow(const Game& game) {
  const World& world = game.world();
  {
    const Meter::Lap lap(meter_, "cabelo e roupa");
    if (auto done = figures_->follow(world, game.probe()); !done) return done;
    if (auto done = sparks_->follow(world, game.probe()); !done) return done;
  }
  const Meter::Lap lap(meter_, "telas");
  if (auto done = speak(world); !done) return done;
  return screens_->follow(world);
}

Result<void> Picture::speak(const World& world) {
  const std::string wanted = stateText(world, "language");
  if (spoken_ == wanted) return {};
  const std::vector<std::string> known = folder_->languages();
  if (known.empty()) return {};
  const std::vector<std::string> asked = !wanted.empty() ? std::vector{wanted}
                                         : live_         ? Window::languages()
                                                         : std::vector<std::string>{};
  std::string language = wanted.empty() ? known.front() : wanted;
  for (const std::string& one : asked) {
    const std::string base = one.substr(0, one.find('-'));
    const bool exact = std::ranges::contains(known, one);
    if (!exact && !std::ranges::contains(known, base)) continue;
    language = exact ? one : base;
    break;
  }
  const std::string file = "texts/" + language + ".luau";
  const auto source = folder_->read(file);
  if (!source) return std::unexpected(source.error());
  auto texts = readTexts(language, file, *source);
  if (!texts) return std::unexpected(std::move(texts).error());
  if (const auto name = texts->phrases.find("title"); name != texts->phrases.end()) title_ = name->second.one;
  if (auto done = screens_->speak(*std::move(texts)); !done) return done;
  spoken_ = wanted;
  language_ = language;
  return {};
}

Result<void> Picture::cover(std::optional<float> time) {
  if (!time) {
    opening_.reset();
    return {};
  }
  time_ = *time;
  if (opening_) return {};
  auto opened = Opening::open(renderer_);
  if (!opened) return std::unexpected(std::move(opened).error());
  opening_ = *std::move(opened);
  if (language_.empty()) {  // o jogo não tem textos: vale a língua do sistema
    const std::vector<std::string> asked = live_ ? Window::languages() : std::vector<std::string>{};
    language_ = asked.empty() ? "pt" : asked.front();
  }
  return {};
}

Result<void> Picture::show(const World& world, Extent size, Image* capture) {
  if (auto done = figures_->follow(world); !done) return done;
  if (auto done = sparks_->follow(world, nullptr); !done) return done;
  if (auto done = speak(world); !done) return done;
  {
    const Meter::Lap lap(meter_, "desenho das telas");
    const auto overlay = screens_->draw(renderer_, world, size, how_.part);
    if (!overlay) return std::unexpected(overlay.error());
    how_.overlay = *overlay;
    if (opening_) {
      const Meter::Lap drawn(meter_, "abertura");
      how_.overlay = &opening_->over(**overlay, size, time_, language_.starts_with("pt"));
    }
  }
  if (auto done = choose(world); !done) return done;
  const Meter::Lap lap(meter_, "desenho, com a espera pela placa");
  return renderer_.draw(world, {.poses = figures_->poses(), .trails = sparks_->trails()}, size, how_,
                        capture);
}

Result<void> Picture::choose(const World& world) {
  const auto now = std::chrono::steady_clock::now();
  const std::chrono::duration<double, std::milli> went = now - std::exchange(shown_, now);
  const auto wanted = readQuality(world, pacer_ ? pacer_->level() : Preset::high);
  if (!wanted) return std::unexpected(wanted.error());
  how_.quality = wanted->quality;
  if (pacer_ && wanted->automatic) {
    const double limit = stateField<double>(world, "frameLimit");
    const float side = pacer_->next(gpu_->lastFrame(), went.count(), 1000 / (limit > 0 ? limit : 60));
    if (stateField<double>(world, "graphicsScale") <= 0) how_.quality.scale = side;
  }
  if (scale_) how_.quality.scale = static_cast<float>(*scale_) / 100;
  if (!live_) return {};
  gpu_->sync(stateField<bool>(world, "verticalSync"));
  usual_ = usual_ <= 0 ? went.count() : usual_ + ((went.count() - usual_) * 0.05);
  // Quatro vezes por segundo: mais do que isso ninguém lê.
  if (!stateField<bool>(world, "frameMeter")) {
    screens_->measure("");
  } else if (now - measured_ > std::chrono::milliseconds(250)) {
    measured_ = now;
    screens_->measure(std::format("{:.0f} qps · placa {:.1f} ms · {:.0f}%", 1000 / std::max(usual_, 0.01),
                                  gpu_->lastFrame(), how_.quality.scale * 100));
  }
  return {};
}

Result<void> Picture::settle(const World& world, Extent size) {
  renderer_.forget();
  for (int i = 0; i < leadIn; ++i) {
    if (auto done = draw(world, size); !done) return done;
  }
  return {};
}

Result<void> Picture::save(const World& world, Extent size, const std::string& file) {
  Image image;
  how_.part = 1;
  how_.steady = false;
  if (auto done = show(world, size, &image); !done) return done;
  const auto png = writePng(image);
  if (!png) return std::unexpected(png.error());
  return writeFile(pathOf(file), file, *png);
}

Result<void> Picture::printTimes(const Meter& steps) const {
  const auto times = gpu_->times();
  if (!times) return std::unexpected(times.error());
  const auto print = [](const Meter& meter) {
    for (const Meter::Cost& cost : meter.costs())
      std::printf("%s\n", std::format("{:7.3f} ms  {}, no processador", cost.mean(), cost.name).c_str());
  };
  print(steps);
  print(meter_);
  double all = 0;
  for (const PassTime& pass : *times) {
    std::printf("%s\n", std::format("{:7.3f} ms  {}", pass.milliseconds, pass.name).c_str());
    all += pass.milliseconds;
  }
  std::printf("%s\n", std::format("{:7.3f} ms  ao todo, em {}", all, gpu_->name()).c_str());
  std::printf("%s\n", std::format("memória dos modelos e das imagens: {:.1f} MB", held()).c_str());
  if (pacer_) std::printf("%s\n", std::format("escala {:.0f}%", how_.quality.scale * 100).c_str());
  return {};
}

}  // namespace adam
