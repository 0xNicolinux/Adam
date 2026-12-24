#include "player.hpp"
#include "clock.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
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
  open(times, options.times);
  const Input names(game.state()); // confere bindings mesmo sem janela
  if (!automatic)
    openWindow();
  audio = std::make_unique<Audio>(pathOf(options.folder) / "assets", !automatic,
                                  pathOf(options.wav));
}
Player::~Player() {
  audio.reset();
  // Deixa o último quadro chegar à tela antes de desmontar a janela: o Hyprland 0.57 pode cair quando
  // ela some com um quadro ainda agendado.
  if (window && gpu) {
    SDL_WaitForGPUIdle(gpu);
    SDL_Delay(60);
  }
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
  // Abre em até 80% da área livre do monitor; pixel art, ampliada por um número inteiro.
  SDL_Rect room{0, 0, 1600, 900};
  SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &room);
  float by = .8f * std::min(float(room.w) / float(screen.w), float(room.h) / float(screen.h));
  if (screen.pixel)
    by = std::max(1.f, std::floor(by));
  window = SDL_CreateWindow(game.title().c_str(), std::max(64, int(float(screen.w) * by)), std::max(36, int(float(screen.h) * by)),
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
  // O vsync precisa valer desde a criação: ligado depois, há compositor que não o respeita em tela cheia.
  const auto props = SDL_CreateProperties();
  SDL_SetStringProperty(props, SDL_PROP_RENDERER_CREATE_NAME_STRING, SDL_GPU_RENDERER);
  SDL_SetPointerProperty(props, SDL_PROP_RENDERER_CREATE_GPU_DEVICE_POINTER, device);
  if (where) {
    SDL_SetPointerProperty(props, SDL_PROP_RENDERER_CREATE_WINDOW_POINTER, where);
    SDL_SetNumberProperty(props, SDL_PROP_RENDERER_CREATE_PRESENT_VSYNC_NUMBER, 1);
  }
  auto *made = where ? SDL_CreateRendererWithProperties(props) : SDL_CreateGPURenderer(device, nullptr);
  SDL_DestroyProperties(props);
  if (made && where) // regras e placa trabalham ao mesmo tempo, em quadros vizinhos
    SDL_SetGPUAllowedFramesInFlight(device, 2);
  return made;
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
    if (screen.stage && canvas->live) {
      if (window)
        if (int saved = 0; std::ifstream(levelFile()) >> saved)
          canvas->level = std::clamp(saved, 1, 4);
      // O computador pode ter mudado, ou só estava ocupado naquele dia: uma semana depois, tenta um acima.
      std::error_code none;
      const auto since = canvas->level < 4 ? fs::last_write_time(levelFile(), none) : fs::file_time_type::max();
      if (canvas->level < 4 && !none && fs::file_time_type::clock::now() - since > std::chrono::days(7))
        std::ofstream(levelFile()) << ++canvas->level;
      const auto start = SDL_GetTicksNS();
      canvas->prepare([&](float done) {
        if (!window || SDL_GetTicksNS() - start < 150'000'000)
          return; // com o cache do driver pronto, passa sem ninguém ver
        SDL_PumpEvents();
        canvas->waiting("Preparando os gráficos", done);
        SDL_RenderPresent(renderer);
      });
    }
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
std::vector<std::pair<int, J>> Player::tape(const std::string &path) const {
  std::ifstream in(pathOf(path));
  check(in.good(), "não foi possível abrir " + path);
  std::vector<std::pair<int, J>> out;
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
    out.emplace_back(row["steps"].get<int>(), row.value("input", J::object()));
  }
  return out;
}
void Player::run() {
  const int start = game.frame();
  if (window)
    windowLoop();
  else if (!options.replay.empty()) {
    for (const auto &[steps, input] : tape(options.replay))
      for (int n = 0; n < steps && (options.frames < 0 || game.frame() < options.frames); ++n)
        step(input);
  } else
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
  if (key == SDLK_ESCAPE && error.empty() && game.state().value("escape", J()) == "pause")
    return; // o jogo recebe como pause e fecha com s.quit
  if (options.released && key != SDLK_ESCAPE && key != SDLK_F11)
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
    if (const bool full = !(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN); true) {
      SDL_SetWindowFullscreen(window, full);
      if (!record.is_open() && options.replay.empty()) // o menu de opções do jogo acompanha a tecla
        game.prefer("fullscreen", full);
    }
    break;
  case SDLK_F12:
    shot("adam-captura.png");
    break;
  default:
    break;
  }
}
// Quanto dura um quadro da tela onde a janela está, em nanossegundos.
static Uint64 screenPeriod(SDL_Window *window) {
  const auto *mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window));
  const double rate = mode && mode->refresh_rate >= 20 ? double(mode->refresh_rate) : 60;
  return Uint64(1e9 / rate);
}
// Quem joga recebe um aviso e a saída; quem desenvolve, o erro inteiro e a tecla de recarregar.
void Player::stopped(const std::string &what) {
  error = what;
  audio->silence();
  if (!options.released)
    return;
  error = "Algo deu errado e o jogo não consegue continuar. O que você já tinha conquistado está guardado.\n\n"
          "Aperte Esc para sair e abra o jogo de novo.";
  auto path = game.progressPath();
  if (path.empty())
    return;
  std::error_code none;
  fs::create_directories(path.parent_path(), none);
  std::ofstream(path.replace_extension(".erro.txt")) << what << '\n';
  error += "\n\nSe acontecer outra vez, envie este arquivo a quem fez o jogo:\n" + textOf(path);
}
// Onde fica o nível a que o automático chegou neste computador.
fs::path Player::levelFile() const {
  auto path = game.progressPath();
  return path.empty() ? path : path.replace_extension(".video");
}
void Player::judge(float ms, const J &settings, float target) {
  recent.push_back(ms);
  if (recent.size() < 90)
    return;
  auto middle = recent.begin() + 45;
  std::nth_element(recent.begin(), middle, recent.end());
  shownTime = *middle;
  double sum = 0;
  for (const float v : recent)
    sum += double(v);
  shownRate = float(double(recent.size()) * 1000 / sum);
  recent.clear();
  if (!screen.stage || !canvas || !options.replay.empty())
    return;
  const J none = J::object(), *video = lookup(settings, "video");
  if ((video && video->is_object() ? *video : none).value("preset", J("auto")) != "auto") {
    if (canvas->level != 4) { // quem escolhe à mão e depois volta para o automático recomeça a medida
      canvas->level = 4;
      std::error_code none_;
      fs::remove(levelFile(), none_);
    }
    return;
  }
  if (canvas->level <= 1 || shownTime < std::max(20.f, target * 1.25f) || !(SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS))
    return;
  --canvas->level;
  if (const auto file = levelFile(); !file.empty())
    std::ofstream(file) << canvas->level;
}
void Player::meter() {
  char line[64];
  std::snprintf(line, sizeof line, "%.0f FPS  %.1f ms", double(shownRate), double(shownTime));
  SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
  SDL_RenderDebugText(renderer, 9, 9, line);
  SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
  SDL_RenderDebugText(renderer, 8, 8, line);
}
void Player::windowLoop() {
  Input input(game.state());
  Uint64 period = screenPeriod(window);
  Clock clock(SDL_GetTicksNS(), double(period) * 1e-9);
  Pace pace(period);
  // Vsync e limite de quadros, de s.persist.settings: valem assim que mudam.
  auto keepRhythm = [&](const J &mine) {
    const auto wanted = mine.value("fps", J(0));
    Rhythm next{mine.value("vsync", J(true)) != false, wanted.is_number() ? std::clamp(int(wanted.get<double>()), 0, 1000) : 0, period};
    if (next == rhythm)
      return;
    if (next.vsync != rhythm.vsync)
      SDL_SetRenderVSync(renderer, next.vsync ? 1 : 0);
    rhythm = next;
    const Uint64 limit = next.fps > 0 ? Uint64(1e9 / std::max(next.fps, 10)) : 0;
    const bool slower = limit > period + period / 50; // limite acima da tela não muda nada com o vsync
    if (next.vsync && !slower)
      clock.screen(double(period) * 1e-9), pace.follow(period);
    else
      clock.screen(double(limit) * 1e-9), pace.limit(limit);
    recent.clear();
  };
  J before = game.state(); // o passo anterior, para telas acima de 60 Hz
  int last = game.frame();
  double shown = last; // instante do último quadro desenhado, em passos
  bool full = false;
  // A fita, se houver, toma o lugar do teclado; a janela fecha quando ela acaba.
  const auto lines = options.replay.empty() ? std::vector<std::pair<int, J>>{} : tape(options.replay);
  size_t line = 0;
  int played = 0;
  auto previous = SDL_GetTicksNS();
  if (times.is_open())
    times << "quadro,desde_o_anterior,passos,regras,desenho,apresentacao\n";
  // Uma falha não fecha a janela: aparece nela até o F5 recarregar o jogo corrigido.
  auto attempt = [&](const char *what, auto action) {
    try {
      action();
      return true;
    } catch (const std::exception &e) {
      std::cerr << what << ": " << e.what() << '\n';
      stopped(e.what());
      return false;
    }
  };
  for (bool quit = false; !quit;) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      input.event(e);
      if (e.type == SDL_EVENT_QUIT)
        quit = true;
      if (e.type == SDL_EVENT_WINDOW_DISPLAY_CHANGED || e.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED ||
          e.type == SDL_EVENT_WINDOW_ENTER_FULLSCREEN || e.type == SDL_EVENT_WINDOW_LEAVE_FULLSCREEN ||
          e.type == SDL_EVENT_WINDOW_EXPOSED || e.type == SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED) {
        period = screenPeriod(window), rhythm.screen = 0;
      }
      if (e.type == SDL_EVENT_RENDER_TARGETS_RESET && canvas)
        canvas->forget();
      if (e.type == SDL_EVENT_RENDER_DEVICE_RESET && canvas)
        attempt("desenho", [&] { canvas->reload(game.state()); });
      if (e.type == SDL_EVENT_RENDER_DEVICE_LOST) { // sem a placa não há nem como desenhar o aviso
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, game.title().c_str(),
                                 "A placa de vídeo parou de responder e o jogo precisa fechar. Seu progresso está guardado.", window);
        quit = true;
      }
      if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && options.released && !error.empty())
        quit = true;
      if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat)
        attempt("atalho", [&] { hotkey(e.key.key, quit); });
    }
    const J none = J::object(), *kept = lookup(game.state(), "persist.settings");
    const J settings = kept && kept->is_object() ? *kept : none;
    keepRhythm(settings);
    const auto began = SDL_GetTicksNS();
    judge(float(double(began - previous) * 1e-6), settings, rhythm.fps ? 1000.f / float(rhythm.fps) : 0);
    const int steps = clock.advance(began);
    if (error.empty())
      attempt("regras", [&] {
        for (int n = 0; n < steps; ++n) {
          SDL_FPoint mouse, pointer;
          SDL_GetMouseState(&mouse.x, &mouse.y);
          SDL_RenderCoordinatesFromWindow(renderer, mouse.x, mouse.y, &pointer.x,
                                          &pointer.y);
          before = game.state();
          const J *chosen = lookup(before, "persist.settings");
          const J &mine = chosen && chosen->is_object() ? *chosen : none;
          input.use(mine.value("keys", none));
          if (const bool wanted = mine.value("fullscreen", J(false)) == true; wanted != full)
            SDL_SetWindowFullscreen(window, full = wanted);
          const J typed = input.take(pointer);
          if (options.replay.empty())
            step(typed);
          else {
            while (line < lines.size() && played >= lines[line].first)
              ++line, played = 0;
            if (line == lines.size() || (options.frames >= 0 && game.frame() >= options.frames)) {
              quit = true;
              break;
            }
            ++played;
            step(lines[line].second);
          }
          if (const J *shake = lookup(game.state(), "rumble");
              shake && shake->is_object() && mine.value("vibration", J(true)) == true)
            input.rumble(*shake);
          if (game.state().value("quit", J(false)) == true)
            quit = true;
          last = game.frame();
        }
      });
    const auto ruled = SDL_GetTicksNS();
    if (!quit && (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED)) { // ninguém vê: as regras seguem, a placa descansa
      previous = began;
      recent.clear();
      SDL_Delay(15);
      continue;
    }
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
        canvas->message("O jogo parou", options.released ? error : error + "\n\nCorrija o arquivo e aperte F5.");
      else
        fail("não há como desenhar: " + error);
    }
    else if (settings.value("meter", J(false)) == true)
      meter();
    const auto drew = SDL_GetTicksNS();
    SDL_RenderPresent(renderer);
    if (times.is_open()) {
      const auto ms = [](Uint64 from, Uint64 to) { return double(to - from) * 1e-6; };
      times << game.frame() << ',' << ms(previous, began) << ',' << steps << ',' << ms(began, ruled) << ',' << ms(ruled, drew) << ',' << ms(drew, SDL_GetTicksNS()) << '\n';
    }
    previous = began;
    if (const auto rest = pace.wait(SDL_GetTicksNS()))
      SDL_DelayPrecise(rest);
  }
}
} // namespace adam
