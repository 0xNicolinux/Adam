#include "view.hpp"
#include "audio/scene_audio.hpp"
#include "inspector.hpp"
#include "painter.hpp"
#include <array>
#include <stdexcept>

namespace adam {
View::View(bool head, bool play, const std::string &dir, const J &scene)
    : play(play) {
  int width = play ? 960 : 1240;
  if (head) {
    surface = SDL_CreateSurface(width, 540, SDL_PIXELFORMAT_RGBA32);
    r = SDL_CreateSoftwareRenderer(surface);
  } else {
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD))
      throw std::runtime_error(SDL_GetError());
    w = SDL_CreateWindow("Adam   /   Review", width, 540,
                         SDL_WINDOW_RESIZABLE);
    if (w)
      r = SDL_CreateRenderer(w, "vulkan");
    if (w && !r)
      r = SDL_CreateRenderer(w, nullptr);
    speaker.open();
  }
  check(r, SDL_GetError());
  SDL_SetRenderLogicalPresentation(r, width, 540,
                                   SDL_LOGICAL_PRESENTATION_LETTERBOX);
  canvas.open(r, dir, scene);
  fonts = std::make_unique<text::Fonts>(dir + "/assets");
  loadSounds(mixer, dir, scene);
  if (!head && scene.isMember("wav"))
    mixer.open();
}
View::~View() {
  mixer.close();
  canvas.clear();
  fonts.reset();
  speaker.close();
  SDL_DestroyRenderer(r);
  SDL_DestroyWindow(w);
  SDL_DestroySurface(surface);
  SDL_Quit();
}
void View::sounds(const J &state) {
  if (state.isMember("sounds")) {
    playSounds(mixer, state);
    if (!w) {
      std::array<float, 1600> buffer;
      mixer.render(buffer);
    }
  }
  synth.step(speaker, state["sound"].asInt(), state.get("tone", 0).asDouble());
}
void View::draw(const J &s, bool paused) {
  paint(r, 0x2e2e2e);
  SDL_RenderClear(r);
  selected %= s["entities"].size();
  if (!canvas.draw(s))
    drawScene(r, *fonts, s, paused ? selected : -1);
  if (!play) {
    drawInspector(r, *fonts, s, selected, paused);
  } else if (paused) {
    fillRect(r, 360, 238, 240, 64, 0x222222);
    drawLabel(r, *fonts, 434, 252, "Pausado", 0xffffff, 26, "bold");
  }
}
void View::snap(const std::string &path) {
  auto *p = SDL_RenderReadPixels(r, nullptr);
  check(p, SDL_GetError());
  bool ok = path.ends_with(".png") ? SDL_SavePNG(p, path.c_str())
                                   : SDL_SaveBMP(p, path.c_str());
  SDL_DestroySurface(p);
  check(ok, SDL_GetError());
}
} // namespace adam
