#include "player.hpp"
#include "audio/scene_audio.hpp"
#include "input/input.hpp"
#include "runtime/agent.hpp"
#include "runtime/session.hpp"
#include "runtime/timing.hpp"
#include <SDL3/SDL_opengl.h>
#include <algorithm>
#include <iostream>

namespace adam::studio {
namespace {
class Session : public AgentSession {
  Stage &stage;
  bool profile = false;
  double simulation = 0, render = 0, worst = 0;
  int frames = 0;
  J times;

public:
  explicit Session(Stage &stage) : stage(stage) {}
  void restore(const J &cmd) override {
    stage.game->load(cmd["load"].asString());
  }
  void begin(const J &cmd) override {
    profile = cmd.get("profile", false).asBool();
    times = J(Json::arrayValue);
    frames = 0;
    simulation = render = worst = 0;
    if (profile) {
      stage.draw(true);
      glFinish();
    }
  }
  void tick(const J &input) override {
    if (!profile) {
      stage.game->tick(input);
      return;
    }
    auto start = SDL_GetTicksNS();
    stage.game->tick(input);
    auto middle = SDL_GetTicksNS();
    if (stage.document)
      stage.document->scene = stage.game->state();
    stage.draw(true);
    glFinish();
    auto end = SDL_GetTicksNS();
    simulation += (middle - start) * 1e-6;
    render += (end - middle) * 1e-6;
    worst = std::max(worst, (end - start) * 1e-6);
    times.append((end - start) * 1e-6);
    ++frames;
  }
  void save(const std::string &path) override { stage.game->save(path); }
  void settle() override {
    if (stage.document) {
      stage.document->scene = stage.game->state();
      stage.document->inspect();
    }
  }
  void shot(const std::string &path) override { stage.capture(path); }
  J reply(const J &) override {
    if (!profile)
      return stage.game->state();
    J result;
    int n = std::max(frames, 1);
    result["state"] = stage.game->state();
    result["steps"] = frames;
    result["mean_ms"] = (simulation + render) / n;
    result["simulation_ms"] = simulation / n;
    result["render_ms"] = render / n;
    result["max_ms"] = worst;
    result["frame_ms"] = std::move(times);
    return result;
  }
};

void reload(Stage &stage, const std::string &dir) {
  auto next = reloaded(dir, true, stage.game->state());
  if (stage.canvas)
    stage.canvas = std::make_unique<three::Canvas3D>(dir);
  stage.game->adopt(std::move(next));
}

// false quando a janela deve fechar.
bool events(Stage &stage, const std::string &dir, Input &controls) {
  SDL_Event event;
  while (SDL_PollEvent(&event)) {
    controls.event(event);
    if (event.type == SDL_EVENT_QUIT)
      return false;
    if (event.type != SDL_EVENT_KEY_DOWN || event.key.repeat)
      continue;
    auto key = event.key.key;
    if (key == SDLK_ESCAPE)
      return false;
    try {
      sessionKey(key, *stage.game, [&] { reload(stage, dir); });
      if (key == SDLK_F12)
        stage.display->save("review.png");
    } catch (const std::exception &e) {
      std::cerr << e.what() << std::endl;
    }
  }
  return true;
}

void window(Stage &stage, const std::string &dir) {
  stage.draw(false);
  auto &display = *stage.display;
  SDL_SetWindowResizable(display.window, true);
  Input controls;
  audio::Mixer mixer;
  loadSounds(mixer, dir, stage.game->state());
  mixer.open();
  FixedStep clock(SDL_GetTicksNS());
  while (events(stage, dir, controls)) {
    float x, y;
    SDL_GetMouseState(&x, &y);
    three::Canvas3D::pointer(display.window, x, y);
    J held = controls.sample(x, y);
    clock.advance(SDL_GetTicksNS());
    while (clock.consume()) {
      stage.game->tick(controls.consume(held));
      const J &state = stage.game->state();
      int tone = state.get("sound", 0).asInt();
      if (tone)
        display.sound(tone < 0, std::clamp(tone, 60, 4000));
      playSounds(mixer, state);
    }
    if (stage.document)
      stage.document->scene = stage.game->state();
    stage.draw(false);
    SDL_GL_SwapWindow(display.window);
    SDL_Delay(1);
  }
}
} // namespace

void play(Stage &stage, const std::string &dir, bool agent,
          const std::string &shot, bool validate) {
  check(stage.game->state()["dimension"].asInt() == 3, "expected 3D project");
  if (agent) {
    Session session(stage);
    serveSession(std::cin, std::cout, session);
  } else if (!shot.empty() || validate) {
    if (!shot.empty())
      stage.capture(shot);
    std::cout << dump(stage.game->state()) << std::endl;
  } else
    window(stage, dir);
}
} // namespace adam::studio
