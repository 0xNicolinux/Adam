#include "player.hpp"
#include "clock.hpp"
#include <algorithm>
#include <iostream>

namespace adam {
Player::Player(Options o)
    : options(std::move(o)), game(pathOf(options.folder)), screen(Screen::of(game.state())) {
  const bool automatic = options.agent || options.headless;
  if (!options.load.empty())
    game.load(pathOf(options.load));
  if (!options.persist.empty())
    game.keepProgress(pathOf(options.persist));
  else if (!automatic && options.replay.empty() && options.record.empty())
    game.keepProgress(game.progressPath());
  auto open = [](std::ofstream &file, const std::string &path) {
    if (path.empty())
      return;
    file.open(pathOf(path), std::ios::binary);
    check(file.good(), "não foi possível gravar " + path);
  };
  check(options.record.empty() || options.record != options.replay,
        "--record e --replay não podem usar o mesmo arquivo");
  open(record, options.record);
  open(trace, options.trace);
  open(digest, options.digest);
  const Input names(game.state()); // confere bindings mesmo sem janela
  if (!automatic)
    openWindow();
  audio = std::make_unique<Audio>(pathOf(options.folder) / "assets", !automatic,
                                  pathOf(options.wav));
}
Player::~Player() {
  audio.reset();
  canvas.reset();
  SDL_DestroyTexture(page);
  SDL_DestroyRenderer(renderer);
  if (gpu)
    SDL_DestroyGPUDevice(gpu);
  SDL_DestroySurface(surface);
  SDL_DestroyWindow(window);
  SDL_Quit();
}
void Player::openWindow() {
  check(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD), SDL_GetError());
  // Telas pequenas (pixel art) abrem ampliadas por um número inteiro.
  const int by = std::max(1, std::min(1280 / screen.w, 720 / screen.h));
  window = SDL_CreateWindow(game.title().c_str(), screen.w * by, screen.h * by,
                            SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
  check(window, SDL_GetError());
  renderer = screen.stage ? stageRenderer(window) : SDL_CreateRenderer(window, nullptr);
  check(renderer, SDL_GetError());
  SDL_SetRenderVSync(renderer, 1);
  SDL_SetRenderLogicalPresentation(renderer, screen.w, screen.h,
                                   screen.pixel ? SDL_LOGICAL_PRESENTATION_INTEGER_SCALE
                                                : SDL_LOGICAL_PRESENTATION_LETTERBOX);
}
// O palco usa a placa. Os shaders são SPIR-V, então o caminho é sempre o Vulkan.
SDL_Renderer *Player::stageRenderer(SDL_Window *where) {
  auto *device = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, false, "vulkan");
  check(device, std::string("este jogo precisa de uma placa de vídeo com Vulkan: ") + SDL_GetError());
  gpu = device;
  return SDL_CreateGPURenderer(device, where);
}
void Player::openSurface() {
  if (screen.stage) {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
    check(SDL_Init(SDL_INIT_VIDEO), SDL_GetError());
    renderer = stageRenderer(nullptr);
    check(renderer, SDL_GetError());
    page = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET,
                             screen.w * options.scale, screen.h * options.scale);
    check(page && SDL_SetRenderTarget(renderer, page), SDL_GetError());
    SDL_SetRenderLogicalPresentation(renderer, screen.w, screen.h, SDL_LOGICAL_PRESENTATION_LETTERBOX);
    return;
  }
  surface = SDL_CreateSurface(screen.w * options.scale, screen.h * options.scale,
                              SDL_PIXELFORMAT_RGBA32);
  check(surface, SDL_GetError());
  renderer = SDL_CreateSoftwareRenderer(surface);
  check(renderer, SDL_GetError());
  SDL_SetRenderLogicalPresentation(renderer, screen.w, screen.h,
                                   SDL_LOGICAL_PRESENTATION_LETTERBOX);
}
Canvas &Player::picture() {
  if (!canvas) {
    if (!renderer)
      openSurface();
    canvas = std::make_unique<Canvas>(renderer, pathOf(options.folder), screen);
    canvas->live = window != nullptr || options.live;
  }
  return *canvas;
}
void Player::step(const J &input) {
  check(input.is_object(), "input precisa ser um objeto");
  if (record.is_open())
    record << dump({{"steps", 1}, {"input", input}}) << '\n';
  try {
    game.step(input);
    audio->step(game.state());
  } catch (const std::exception &e) {
    fail("quadro " + std::to_string(game.frame() + 1) + ", entrada " + dump(input) + ": " +
         e.what());
  }
  if (trace.is_open() || digest.is_open())
    observe(input);
}
// O estado vira texto uma vez só: inteiro no trace, um resumo FNV-1a por campo no digest.
void Player::observe(const J &input) {
  std::string state, sums;
  for (const auto &[key, value] : game.state().items()) {
    const auto name = (state.empty() ? "" : ",") + dump(key) + ":", text = dump(value);
    state += name + text;
    if (digest.is_open()) {
      uint64_t sum = 14695981039346656037u;
      for (const unsigned char c : text)
        sum = (sum ^ c) * 1099511628211u;
      sums += name + std::to_string(sum);
    }
  }
  if (trace.is_open())
    trace << "{\"input\":" << dump(input) << ",\"state\":{" << state << "}}\n";
  if (digest.is_open())
    digest << '{' << sums << "}\n";
}
void Player::shot(const std::string &path) {
  picture().draw(game.state());
  auto *pixels = SDL_RenderReadPixels(renderer, nullptr);
  check(pixels, SDL_GetError());
  const bool ok = path.ends_with(".bmp") ? SDL_SaveBMP(pixels, path.c_str())
                                         : SDL_SavePNG(pixels, path.c_str());
  SDL_DestroySurface(pixels);
  check(ok, "não foi possível gravar " + path + ": " + SDL_GetError());
}
void Player::reload() {
  check(!record.is_open() && options.replay.empty(),
        "não dá para recarregar durante uma gravação ou replay");
  game.reload();
  if (canvas)
    canvas->reload(game.state());
}

// --- Agente
J Player::profile(int steps, const J &input) {
  std::vector<double> all;
  double rules = 0, draw = 0;
  auto &view = picture();
  for (int n = 0; n < steps; ++n) {
    const auto a = SDL_GetTicksNS();
    step(input);
    const auto b = SDL_GetTicksNS();
    view.draw(game.state());
    SDL_RenderPresent(renderer); // só isto envia os comandos à placa; sem enviar, a memória dela cresce até cair
    const auto c = SDL_GetTicksNS();
    rules += double(b - a) * 1e-6;
    draw += double(c - b) * 1e-6;
    all.push_back(double(c - a) * 1e-6);
  }
  std::sort(all.begin(), all.end());
  const double n = std::max<double>(1, double(all.size()));
  return {{"steps", steps},
          {"rules_ms", rules / n},
          {"draw_ms", draw / n},
          {"p95_ms", all.empty() ? 0 : all[(all.size() * 95 - 1) / 100]},
          {"max_ms", all.empty() ? 0 : all.back()},
          {"over_budget", std::count_if(all.begin(), all.end(),
                                        [](double ms) { return ms > 1000. / 60; })}};
}
J Player::command(const J &cmd) {
  check(cmd.is_object(), "cada linha é um objeto JSON");
  for (const auto &[key, _] : cmd.items())
    check(key == "steps" || key == "input" || key == "until" || key == "get" ||
              key == "load" || key == "save" || key == "shot" || key == "reload" ||
              key == "profile",
          "comando desconhecido: " + key);
  auto path = [&](const char *key) {
    check(cmd[key].is_string(), std::string(key) + " precisa ser um caminho");
    return cmd[key].get<std::string>();
  };
  const auto count = cmd.value("steps", J(0));
  check(count.is_number_integer() && count >= 0 && count <= 100000,
        "steps vai de 0 a 100000");
  if (cmd.contains("load")) {
    check(!record.is_open(), "não dá para carregar um save durante uma gravação");
    game.load(pathOf(path("load")));
    audio->silence();
  }
  if (cmd.value("reload", J(false)) == true)
    reload();
  const auto input = cmd.value("input", J::object());
  const auto until = cmd.value("until", J::object());
  check(until.is_object(), "until é um objeto, como {\"phase\":\"won\"}");
  J reply = J::object();
  if (cmd.value("profile", J(false)) == true)
    reply["profile"] = profile(count, input);
  else {
    auto reached = [&] {
      return !until.empty() && std::all_of(until.items().begin(), until.items().end(),
                                           [&](const auto &item) {
                                             const J *v = lookup(game.state(), item.key());
                                             return v && *v == item.value();
                                           });
    };
    bool done = reached();
    for (int n = 0; n < count && !done; ++n) {
      step(input);
      done = reached();
    }
    if (!until.empty())
      reply["reached"] = done;
  }
  if (cmd.contains("save"))
    game.save(pathOf(path("save")));
  if (cmd.contains("shot"))
    shot(path("shot"));
  if (cmd.contains("get")) {
    check(cmd["get"].is_array(), "get é uma lista de caminhos, como [\"entities.hero.x\"]");
    auto &values = reply["get"] = J::object();
    for (const auto &field : cmd["get"]) {
      check(field.is_string(), "get é uma lista de textos");
      const J *v = lookup(game.state(), field);
      values[field.get<std::string>()] = v ? *v : J();
    }
  }
  if (reply.empty())
    return game.state();
  reply["frame"] = game.frame();
  return reply;
}
int Player::serve(std::istream &in, std::ostream &out) {
  int failures = 0;
  for (std::string line; std::getline(in, line);) {
    if (line.find_first_not_of(" \t\r") == std::string::npos)
      continue;
    J reply;
    try {
      reply = command(parse(line, "comando"));
    } catch (const std::exception &e) {
      ++failures;
      reply = {{"error", e.what()}, {"frame", game.frame()}};
    }
    out << dump(reply) << std::endl;
  }
  return failures;
}

// --- Fita, lote e janela
void Player::tape(const std::string &path) {
  std::ifstream in(pathOf(path));
  check(in.good(), "não foi possível abrir " + path);
  int number = 0;
  for (std::string line; std::getline(in, line);) {
    ++number;
    if (line.find_first_not_of(" \t\r") == std::string::npos)
      continue;
    const auto where = path + ":" + std::to_string(number);
    const auto row = parse(line, where);
    check(row.is_object() && row.contains("steps") && row["steps"].is_number_integer() &&
              row["steps"] >= 0,
          where + ": esperado {\"steps\":N,\"input\":{...}}");
    const auto input = row.value("input", J::object());
    for (int n = row["steps"]; n > 0; --n) {
      if (options.frames >= 0 && game.frame() >= options.frames)
        return;
      if (!window) {
        step(input);
        continue;
      }
      // Numa janela a fita passa na velocidade do jogo, para uma pessoa assistir.
      SDL_Event e;
      while (SDL_PollEvent(&e))
        if (e.type == SDL_EVENT_QUIT ||
            (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_ESCAPE))
          return;
      const auto start = SDL_GetTicksNS();
      step(input);
      picture().draw(game.state());
      SDL_RenderPresent(renderer);
      if (const auto spent = SDL_GetTicksNS() - start; spent < 16666667)
        SDL_DelayPrecise(16666667 - spent);
    }
  }
}
void Player::run() {
  const int start = game.frame();
  if (!options.replay.empty())
    tape(options.replay);
  else if (window)
    windowLoop();
  else
    for (const int end = options.frames < 0 ? start + 600 : options.frames;
         game.frame() < end;)
      step(J::object());
  if (!options.save.empty())
    game.save(pathOf(options.save));
  if (!options.shot.empty())
    shot(options.shot);
  if (options.headless)
    std::cout << dump(game.state()) << std::endl;
}
void Player::hotkey(SDL_Keycode key, bool &quit) {
  if (key == SDLK_ESCAPE && game.state().value("escape", J()) == "pause")
    return; // o jogo recebe como pause e fecha com s.quit
  if (options.released && key != SDLK_ESCAPE && key != SDLK_F11 && key != SDLK_F12)
    return;
  switch (key) {
  case SDLK_ESCAPE:
    quit = true;
    break;
  case SDLK_F5:
    reload();
    error.clear();
    break;
  case SDLK_F6:
    game.save("adam-save.json");
    break;
  case SDLK_F9:
    check(!record.is_open(), "não dá para carregar um save durante uma gravação");
    game.load("adam-save.json");
    audio->silence();
    error.clear();
    break;
  case SDLK_F11:
    SDL_SetWindowFullscreen(window, !(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN));
    break;
  case SDLK_F12:
    shot("adam-captura.png");
    break;
  default:
    break;
  }
}
void Player::windowLoop() {
  Input input(game.state());
  Clock clock(SDL_GetTicksNS());
  J before = game.state(); // o passo anterior, para telas acima de 60 Hz
  int last = game.frame();
  double shown = last; // instante do último quadro desenhado, em passos
  bool full = false;
  // Uma falha não fecha a janela: aparece nela até o F5 recarregar o jogo corrigido.
  auto attempt = [&](const char *what, auto action) {
    try {
      action();
      return true;
    } catch (const std::exception &e) {
      std::cerr << what << ": " << e.what() << '\n';
      error = e.what();
      audio->silence();
      return false;
    }
  };
  for (bool quit = false; !quit;) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      input.event(e);
      if (e.type == SDL_EVENT_QUIT)
        quit = true;
      if (e.type == SDL_EVENT_RENDER_TARGETS_RESET && canvas)
        canvas->forget();
      if (e.type == SDL_EVENT_RENDER_DEVICE_RESET && canvas)
        attempt("desenho", [&] { canvas->reload(game.state()); });
      if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat)
        attempt("atalho", [&] { hotkey(e.key.key, quit); });
    }
    const int steps = clock.advance(SDL_GetTicksNS());
    if (error.empty())
      attempt("regras", [&] {
        for (int n = 0; n < steps; ++n) {
          SDL_FPoint mouse, pointer;
          SDL_GetMouseState(&mouse.x, &mouse.y);
          SDL_RenderCoordinatesFromWindow(renderer, mouse.x, mouse.y, &pointer.x,
                                          &pointer.y);
          before = game.state();
          const J none = J::object(), *chosen = lookup(before, "persist.settings");
          const J &mine = chosen && chosen->is_object() ? *chosen : none;
          input.use(mine.value("keys", none));
          if (const bool wanted = mine.value("fullscreen", J(false)) == true; wanted != full)
            SDL_SetWindowFullscreen(window, full = wanted);
          step(input.take(pointer));
          if (const J *shake = lookup(game.state(), "rumble");
              shake && shake->is_object() && mine.value("vibration", J(true)) == true)
            input.rumble(*shake);
          if (game.state().value("quit", J(false)) == true)
            quit = true;
          last = game.frame();
        }
      });
    if (error.empty())
      attempt("desenho", [&] {
        // Um save carregado ou uma recarga não têm passo anterior.
        const double t = game.frame() == last ? clock.fraction() : 1;
        const double now = game.frame() - 1 + t;
        picture().elapsed = float(std::clamp((now - shown) / 60, 0., .1));
        shown = now;
        picture().draw(t >= 1 || screen.smooth.empty()
                           ? game.state()
                           : between(before, game.state(), t, screen.smooth, screen.w / 8.));
      });
    if (!error.empty()) {
      if (canvas)
        canvas->message("O jogo parou", error + "\n\nCorrija o arquivo e aperte F5.");
      else {
        std::cerr << "não há como desenhar: " << error << '\n';
        return;
      }
    }
    SDL_RenderPresent(renderer);
    // Sem vsync (janela escondida, alguns drivers) o laço não pode girar solto.
    if (!steps)
      SDL_DelayNS(1000000);
  }
}
} // namespace adam
