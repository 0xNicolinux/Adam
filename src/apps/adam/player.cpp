#include "player.hpp"
#include "runtime/session.hpp"
#include "runtime/timing.hpp"
#include <algorithm>
#include <iostream>
#include <spdlog/spdlog.h>
#include <sstream>
#include <stdexcept>

namespace adam {
Player::Player(const Options &o)
    : options(o), game(o.dir, o.restricted),
      view(o.head, o.play, o.dir, game.state()) {
  if (!o.load.empty())
    game.load(o.load);
  if (!o.persist.empty())
    game.keepProgress(o.persist);
  else if (!o.head && o.record.empty() && o.replay.empty())
    game.keepProgress(game.persistPath());
  const J &s = game.state();
  if (s.isMember("bindings"))
    for (auto &name : s["bindings"].getMemberNames()) {
      check(s["bindings"][name].isString(),
            "scene.json bindings." + name + " precisa ser o nome de uma tecla");
      auto code = SDL_GetScancodeFromName(s["bindings"][name].asCString());
      check(code != SDL_SCANCODE_UNKNOWN, "unknown binding " + name);
      bindings.emplace_back(name, code);
    }
  if (!o.trace.empty()) {
    check(o.trace != o.record && o.trace != o.replay,
          "trace conflicts with tape");
    trace.open(o.trace);
    check(trace.good(), "cannot open trace");
  }
  if (!o.replay.empty()) {
    tape.open(o.replay);
    check(tape.good() && o.record.empty(),
          "invalid replay or simultaneous recording");
  }
  if (!o.record.empty()) {
    record.open(o.record);
    check(record.good(), "record open failed");
  }
  if (o.head && !o.agent && o.replay.empty() && o.limit < 0)
    options.limit = 600;
}
void Player::reload() {
  check(options.record.empty() && options.replay.empty(),
        "reload during recording");
  Game next = reloaded(options.dir, options.restricted, game.state());
  view.canvas.reload(options.dir, next.state());
  game.adopt(std::move(next));
}
bool Player::restores(const J &cmd) const {
  return cmd.isMember("load") || cmd.isMember("reload");
}
void Player::restore(const J &cmd) {
  check(options.record.empty(), "load during recording");
  if (cmd.isMember("load"))
    game.load(cmd["load"].asString());
  if (cmd.get("reload", false).asBool())
    reload();
}
void Player::begin(const J &cmd) {
  measureFrames = cmd.get("profile_frames", false).asBool();
  samples.clear();
  sim = render = audioMs = 0;
}
void Player::tick(const J &input) {
  if (record.is_open()) {
    record << dump(input) << '\n';
    check(record.good(), "record failed");
  }
  if (input.isMember("edit")) {
    check(input["edit"].isUInt(), "invalid edit index");
    game.moveEntity(input["edit"].asUInt(), input["x"].asInt(),
                    input["y"].asInt());
    return;
  }
  double stepMs = 0;
  try {
    auto begin = SDL_GetTicksNS();
    game.tick(input);
    auto ms = (SDL_GetTicksNS() - begin) / 1e6;
    stepMs = ms;
    total += ms;
    worst = std::max(worst, ms);
  } catch (const std::exception &e) {
    throw std::runtime_error("frame " + std::to_string(frame + 1) + " input " +
                             dump(input) + ": " + e.what());
  }
  frame++;
  if (trace.is_open()) {
    J row;
    row["input"] = input;
    row["state"] = game.state();
    trace << dump(row) << '\n';
    check(trace.good(), "cannot write trace");
  }
  auto start = measureFrames ? SDL_GetTicksNS() : 0;
  view.sounds(game.state());
  if (measureFrames) {
    auto middle = SDL_GetTicksNS();
    view.draw(game.state(), false);
    check(SDL_FlushRenderer(view.r), SDL_GetError());
    double drawMs = (SDL_GetTicksNS() - middle) * 1e-6;
    double soundMs = (middle - start) * 1e-6;
    samples.push_back(stepMs + soundMs + drawMs);
    sim += stepMs;
    render += drawMs;
    audioMs += soundMs;
  }
}
void Player::shot(const std::string &path) {
  view.draw(game.state(), false);
  view.snap(path);
}
J Player::reply(const J &cmd) {
  if (measureFrames) {
    J stats;
    stats["state"] = game.state();
    stats["steps"] = int(samples.size());
    double n = std::max<size_t>(1, samples.size());
    stats["simulation_ms"] = sim / n;
    stats["render_ms"] = render / n;
    stats["audio_ms"] = audioMs / n;
    stats["mean_ms"] = (sim + render + audioMs) / n;
    auto &frames = stats["frame_ms"] = J(Json::arrayValue);
    for (auto ms : samples)
      frames.append(ms);
    std::sort(samples.begin(), samples.end());
    stats["p95_ms"] =
        samples.empty() ? 0 : samples[(samples.size() * 95 - 1) / 100];
    stats["max_ms"] = samples.empty() ? 0 : samples.back();
    stats["over_budget"] =
        int(std::count_if(samples.begin(), samples.end(),
                          [](double ms) { return ms > 1000. / 60; }));
    return stats;
  }
  if (!cmd.get("profile", false).asBool())
    return game.state();
  J stats;
  stats["state"] = game.state();
  stats["mean_ms"] = total / std::max(1, frame);
  stats["max_ms"] = worst;
  stats["steps"] = frame;
  return stats;
}
void Player::events(Input &controls, bool &single, bool &capture) {
  SDL_Event ev;
  while (SDL_PollEvent(&ev)) {
    controls.event(ev);
    if (ev.type == SDL_EVENT_QUIT)
      quit = true;
    if (ev.type != SDL_EVENT_KEY_DOWN)
      continue;
    auto key = ev.key.key;
    if (!ev.key.repeat && options.replay.empty() && options.record.empty()) {
      try {
        sessionKey(key, game, [&] { reload(); });
      } catch (const std::exception &e) {
        spdlog::error("{}", e.what());
      }
    }
    if (key == SDLK_ESCAPE)
      quit = true;
    if (key == SDLK_F12)
      capture = true;
    // Teclas do inspetor. Com --play elas pertencem ao jogo.
    if (options.play)
      continue;
    if (key == SDLK_SPACE && !ev.key.repeat)
      paused = !paused;
    if (key == SDLK_N)
      single = true;
    if (key == SDLK_TAB)
      view.selected = (view.selected + 1) % game.state()["entities"].size();
    if (paused && options.replay.empty()) {
      int dx = (key == SDLK_RIGHT) - (key == SDLK_LEFT),
          dy = (key == SDLK_DOWN) - (key == SDLK_UP);
      if (dx || dy) {
        J edit;
        edit["edit"] = view.selected;
        edit["x"] = dx;
        edit["y"] = dy;
        tick(edit);
      }
    }
  }
}
J Player::held(Input &controls) {
  float x, y, mx, my;
  SDL_GetMouseState(&x, &y);
  SDL_RenderCoordinatesFromWindow(view.r, x, y, &mx, &my);
  J input = controls.sample(mx, my);
  auto keys = SDL_GetKeyboardState(nullptr);
  for (auto &[key, code] : bindings)
    input[key] = bool(keys[code]);
  return input;
}
void Player::run() {
  std::unique_ptr<Input> controls;
  if (!options.head)
    controls = std::make_unique<Input>();
  auto start = SDL_GetTicksNS();
  FramePacer pacer(start);
  while (!quit && (options.limit < 0 || frame < options.limit)) {
    bool single = false, capture = false;
    J input(Json::objectValue), pressed(Json::objectValue);
    input["auto"] = options.bot;
    if (controls) {
      events(*controls, single, capture);
      pressed = held(*controls);
    }
    if (!paused || single) {
      if (!options.replay.empty()) {
        std::string line;
        if (!std::getline(tape, line))
          break;
        std::istringstream row(line);
        try {
          input = parse(row);
        } catch (const std::exception &e) {
          throw std::runtime_error(options.replay + " linha " +
                                   std::to_string(frame + 1) + ": " + e.what());
        }
      } else if (controls) {
        input = controls->consume(pressed);
        input["auto"] = options.bot;
      }
      tick(input);
    }
    if (!options.head) {
      view.draw(game.state(), paused);
      if (capture)
        view.snap("review.bmp");
      SDL_RenderPresent(view.r);
      if (auto wait = pacer.delay(SDL_GetTicksNS()))
        SDL_DelayNS(wait);
    }
  }
  if (!options.shot.empty()) {
    view.draw(game.state(), paused);
    view.snap(options.shot);
  }
  if (!options.save.empty())
    game.save(options.save);
  J report;
  report["mean_ms"] = total / std::max(1, frame);
  report["max_ms"] = worst;
  report["state"] = game.state();
  report["renderer"] = SDL_GetRendererName(view.r);
  report["ticks_per_second"] =
      frame * 1e9 / std::max<Uint64>(1, SDL_GetTicksNS() - start);
  std::cout << dump(report) << std::endl;
}
} // namespace adam
