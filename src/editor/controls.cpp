#include "controls.hpp"
#include "json_vec.hpp"
#include <algorithm>
#include <cmath>

namespace adam::editor {
using three::V;

void interact(SceneDocument &doc, three::Display &display,
              const std::filesystem::path &path, bool &ui,
              const std::function<void()> &redraw) {
  bool quit = false;
  while (!quit) {
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
      if (ev.type == SDL_EVENT_QUIT)
        quit = true;
      if (ev.type == SDL_EVENT_MOUSE_MOTION) {
        doc.scene["yaw"] = doc.scene["yaw"].asFloat() + ev.motion.xrel * .15;
        doc.scene["pitch"] = std::clamp(
            doc.scene["pitch"].asFloat() - ev.motion.yrel * .15f, -89.f, 89.f);
      }
      if (ev.type != SDL_EVENT_KEY_DOWN)
        continue;
      auto key = ev.key.key;
      J c;
      if (key == SDLK_ESCAPE)
        quit = true;
      if (key == SDLK_TAB)
        doc.selected = (doc.selected + 1) % doc.nodes().size();
      if (key == SDLK_F1)
        ui = !ui;
      if (key == SDLK_F5)
        doc.save((path.parent_path() / "edited.json").string());
      if (key == SDLK_F12) {
        redraw();
        display.save("studio.png");
      }
      if (key == SDLK_Z)
        c["undo"] = true;
      if (key == SDLK_Y)
        c["redo"] = true;
      if (key == SDLK_R)
        c["rotate"] = 15;
      if (key == SDLK_EQUALS || key == SDLK_MINUS)
        c["scale"] = doc.nodes()[doc.selected].get("scale", 1).asFloat() *
                     (key == SDLK_EQUALS ? 1.1 : .91);
      V move((key == SDLK_RIGHT) - (key == SDLK_LEFT),
             (key == SDLK_PAGEUP) - (key == SDLK_PAGEDOWN),
             (key == SDLK_UP) - (key == SDLK_DOWN));
      if (move != V(0))
        c["move"] = array3(move * .1f);
      if (!c.isNull())
        doc.edit(c);
    }
    auto keys = SDL_GetKeyboardState(nullptr);
    float yaw = glm::radians(doc.scene["yaw"].asFloat());
    auto direction = V(sin(yaw), 0, cos(yaw));
    doc.scene["camera"] = array3(
        vector3(doc.scene["camera"]) +
        .07f *
            (direction * float(keys[SDL_SCANCODE_W] - keys[SDL_SCANCODE_S]) +
             V(direction.z, 0, -direction.x) *
                 float(keys[SDL_SCANCODE_D] - keys[SDL_SCANCODE_A]) +
             V(0, keys[SDL_SCANCODE_E] - keys[SDL_SCANCODE_Q], 0)));
    redraw();
    SDL_GL_SwapWindow(display.window);
    SDL_Delay(16);
  }
}
} // namespace adam::editor
