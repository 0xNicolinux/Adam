#include "stage.hpp"

namespace adam::studio {
void Stage::draw(bool hidden) {
  if (!display) {
    display = std::make_unique<three::Display>(hidden, canvas ? 1440 : 960,
                                               canvas ? 810 : 540);
    if (canvas) {
      SDL_SetWindowRelativeMouseMode(display->window, false);
      SDL_SetWindowTitle(display->window,
                         game->state().get("title", "Adam").asCString());
    } else
      SDL_SetWindowTitle(display->window, "Adam Studio");
  }
  auto &d = *display;
  if (canvas) {
    canvas->draw(d, game->state());
    return;
  }
  viewport.render(*document, d, ui);
  if (game && document->scene.isMember("hud")) {
    d.rect(22, 20, 385, 40, 0x142835);
    d.text(34, 32, 2, document->scene["hud"].asString(), 0x66efd7);
  }
}
void Stage::capture(const std::string &path) {
  draw(true);
  display->save(path);
}
} // namespace adam::studio
