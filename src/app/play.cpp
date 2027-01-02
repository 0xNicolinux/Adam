#include "app/play.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <format>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "app/folder.hpp"
#include "app/inspector.hpp"
#include "app/keeper.hpp"
#include "app/loader.hpp"
#include "app/navigator.hpp"
#include "app/opening.hpp"
#include "app/options.hpp"
#include "app/picture.hpp"
#include "app/session.hpp"
#include "app/trace.hpp"
#include "app/types.hpp"
#include "base/error.hpp"
#include "base/image.hpp"
#include "base/meter.hpp"
#include "base/png.hpp"
#include "estado/services.hpp"
#include "estado/world.hpp"
#include "jogo/controls.hpp"
#include "jogo/game.hpp"
#include "jogo/library.hpp"
#include "jogo/scenes.hpp"
#include "plataforma/buttons.hpp"
#include "plataforma/window.hpp"
#include "som/sound.hpp"

namespace adam {
namespace {

// Quantos passos de 1/60 s cabem no tempo que passou.
class Clock {
 public:
  // Quanto do próximo passo já passou, de 0 a 1.
  [[nodiscard]] float part() const {
    return std::chrono::duration<float>(owed_) / std::chrono::duration<float>(step);
  }
  int steps() {
    const auto now = std::chrono::steady_clock::now();
    // Depois de uma pausa longa, segue de onde parou em vez de correr atrás.
    owed_ = std::min(owed_ + (now - last_), std::chrono::steady_clock::duration(step * 5));
    last_ = now;
    const auto count = owed_ / step;
    owed_ -= step * count;
    return static_cast<int>(count);
  }

 private:
  static constexpr std::chrono::steady_clock::duration step = std::chrono::microseconds(16667);
  std::chrono::steady_clock::time_point last_ = std::chrono::steady_clock::now();
  std::chrono::steady_clock::duration owed_{};
};

void say(const std::string& text) { std::fprintf(stderr, "%s\n", text.c_str()); }

// Uma partida ao vivo. Um erro não a fecha: ela para, e volta quando o arquivo culpado mudar.
class Live {
 public:
  struct Parts {
    const Options& options;
    Folder& folder;
    Keeper& keeper;
    Window& window;
    Session& session;
    Picture& picture;
    Sound& sound;
    Loader& loader;
  };
  explicit Live(const Parts& parts) : on_(parts), trace_(parts.options.trace) {
    if (!parts.options.inspect.empty()) inspector_.open(parts.options.inspect);
  }

  [[nodiscard]] Result<void> run() {
    if (auto done = open(); !done) return done;
    Clock clock;
    // Os botões são lidos por último, logo antes dos passos: o que se aperta aparece já neste desenho.
    while (!done_) {
      hold();
      accept(on_.picture.ready());
      if (done_ || !Window::poll(!usesButton(on_.session.game.controls(), "Escape"))) break;
      {
        const Meter::Lap lap(trace_.meter(), "arquivos");
        reload();
      }
      inspect();
      int left = clock.steps();
      if (inspector_.paused()) left = inspector_.takeStep() ? 1 : 0;
      for (; left > 0 && !done_; --left) step();
      if (inspector_.paused()) Buttons::forgetTaps();
      const Extent size = on_.window.pixels();
      if (size.width > 0 && !done_) draw(size, clock.part());
      trace_.frame(on_.session.game, on_.picture);
    }
    if (fatal_) {
      const Error why = *fatal_;
      // O progresso não cai junto com a placa.
      if (!halfway_) accept(on_.keeper.save(world()));
      if (on_.picture.lost()) accept(on_.keeper.note(why.text()));
      return std::unexpected(why);
    }
    if (auto done = trace_.save(); !done) return done;
    return halfway_ ? Result<void>{} : on_.keeper.save(world());
  }

 private:
  [[nodiscard]] const World& world() const { return on_.session.game.world(); }

  // Espera a hora do próximo quadro, se a pessoa pediu um limite.
  void hold() {
    const double limit = stateField<double>(world(), "frameLimit");
    const auto now = std::chrono::steady_clock::now();
    if (limit <= 0) return;
    const auto each = std::chrono::duration_cast<std::chrono::steady_clock::duration>(
        std::chrono::duration<double>(1 / std::clamp(limit, 20.0, 1000.0)));
    next_ = std::clamp(next_ + each, now - each, now + each);
    std::this_thread::sleep_until(next_);
  }

  // A abertura da Adam. Nenhum botão a pula, só fechar a janela. Ela segue o relógio, e não os quadros, para
  // não se afastar do som. A partida espera parada e só anda, sem ninguém mexer, quando a câmera entra nela.
  Result<void> open() {
    if (!Window::seen() && !on_.options.opening) return {};  // ninguém veria
    if (auto done = on_.picture.follow(on_.session.game); !done) return done;
    if (auto done = on_.picture.cover(0); !done) return done;
    on_.window.fullscreen(stateField<bool>(world(), "fullscreen"));
    draw(on_.window.pixels(), 1);  // o primeiro quadro é o que demora
    if (auto done = on_.sound.lead(world(), Opening::sound()); !done) return done;
    const auto start = std::chrono::steady_clock::now();
    std::optional<Clock> clock;
    while (!done_) {
      if (!Window::poll(false)) {
        done_ = true;
        break;
      }
      const std::chrono::duration<float> went = std::chrono::steady_clock::now() - start;
      const float time = went.count() * 60;
      if (time >= Opening::whole) break;
      if (auto done = on_.picture.cover(time); !done) return done;
      if (time >= Opening::enter) {
        if (!clock) clock.emplace();
        for (int left = clock->steps(); left > 0 && !done_; --left) step(false);
      }
      const Extent size = on_.window.pixels();
      if (size.width > 0) {
        draw(size, clock ? clock->part() : 1);
      } else {
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
      }
    }
    // O que foi apertado no caminho não vale no jogo.
    if (const auto held = Buttons::pressed()) Buttons::mute(*held);
    Buttons::forgetTaps();
    static_cast<void>(Buttons::takeStrokes());
    return on_.picture.cover({});
  }

  bool accept(const Result<void>& done) {
    if (done) return true;
    if (on_.options.packed || on_.picture.lost()) {  // ninguém vai consertar o arquivo
      if (!fatal_) fatal_ = done.error();
      done_ = true;
      return false;
    }
    say("erro: " + done.error().text());
    stopped_ = true;
    on_.sound.pause(true);
    return false;
  }

  void inspect() {
    if (on_.options.packed) return;
    const bool before = inspector_.paused();
    inspector_.handle(on_.picture, on_.window);
    if (inspector_.takeRestart() && accept(reopen(false, true))) {
      stopped_ = false;
      on_.sound.pause(inspector_.paused());
      say("a partida recomeçou");
    }
    inspector_.show(on_.session.game, on_.picture);
    if (before != inspector_.paused()) on_.sound.pause(inspector_.paused() || stopped_);
  }

  // Aplica os arquivos que mudaram no disco.
  void reload() {
    if (on_.options.packed) return;
    const std::vector<std::string> changed = on_.folder.changed();
    if (changed.empty()) return;
    touched_ = true;
    waiting_.insert(changed.begin(), changed.end());
    on_.loader.rest();
    bool rules = false;
    bool good = true;
    std::set<std::string> names = waiting_;
    for (const std::string& name : waiting_) {
      const auto made = on_.folder.library().renew(name);
      if (!accept(made ? Result<void>{} : std::unexpected(made.error()))) return;
      names.insert(made->begin(), made->end());  // os que só usam um arquivo que mudou
    }
    waiting_.clear();
    for (const std::string& name : names) {
      const bool rule = name.ends_with(".luau") && !name.starts_with("texts/") && !Scenes::isFile(name) &&
                        !Library::isFile(name);
      rules |= rule;
      good &= accept(on_.session.game.renew(name));
      if (!rule) good &= accept(on_.picture.renew(name)) && accept(on_.sound.renew(name));
    }
    if (rules) good &= accept(reopen(names.contains("wave.luau")));
    if (!good) return;
    stopped_ = false;
    on_.sound.pause(false);
    for (const std::string& name : names) say(std::format("mudou: {}", name));
  }

  // As regras novas continuam a mesma partida, a não ser em fresh. Se um passo parou no meio, volta à última
  // foto.
  Result<void> reopen(bool wave, bool fresh = false) {
    touched_ = true;
    const auto source = on_.folder.readSource();
    if (!source) return std::unexpected(source.error());
    const auto threads = threadsFor(on_.options);
    on_.loader.rest();
    const std::vector<std::byte> photo = halfway_ ? rescue_ : on_.session.game.photo();
    auto game = fresh ? Game::start(*source, on_.options.seed, threads, &on_.keeper.data())
                      : Game::open(*source, photo, threads);
    if (!game) return std::unexpected(std::move(game).error());
    if (game->world().adapted())
      say("os componentes mudaram: a partida segue, com os campos novos no começo");
    if (auto done = checkControls(game->controls(), Buttons::known); !done) return done;
    putTypes(on_.folder, *game);
    on_.keeper.applyButtons(*game);
    if (wave && game->wave() != nullptr) {
      if (auto done = on_.picture.reshape(*game->wave()); !done) return done;
    }
    on_.session.game = *std::move(game);
    halfway_ = false;
    return on_.picture.follow(on_.session.game);
  }

  // As ações deste passo. Enquanto uma espera um botão novo, só isso acontece.
  Input input() {
    Game& game = on_.session.game;
    const std::string action = stateText(game.world(), "rebind");
    if (action.empty()) return navigator_.read(game, on_.picture.screens(), on_.window);
    const auto pressed = Buttons::pressed();
    Buttons::forgetTaps();
    if (action == "*") {
      on_.keeper.forgetButtons();
      accept(reopen(false));
      return {{"rebound", true}};
    }
    if (!pressed) return {};
    Buttons::mute(*pressed);
    if (*pressed != "Escape") on_.keeper.rebind(game, action, *pressed);
    return {{"rebound", true}};
  }

  // listens: falso enquanto a abertura cobre o jogo.
  void step(bool listens = true) {
    if (stopped_) return;
    Game& game = on_.session.game;
    if (game.world().frame() % 60 == 0 || rescue_.empty()) {
      const Meter::Lap lap(trace_.meter(), "foto e progresso");
      rescue_ = game.photo();
      accept(on_.keeper.saveSoon(world()));
    }
    const Input now = listens ? input() : Input{};
    if (stopped_) return;
    if (!accept(game.step(now))) {
      halfway_ = true;
      return;
    }
    {
      const Meter::Lap lap(trace_.meter(), "carregador");
      on_.loader.follow();
    }
    accept(on_.keeper.keepStills(on_.picture));
    accept(on_.picture.follow(game));
    {
      const Meter::Lap lap(trace_.meter(), "som");
      accept(on_.sound.follow(world()));
    }
    on_.window.fullscreen(stateField<bool>(world(), "fullscreen"));
    const auto shaking = [&](std::string_view name) {
      return static_cast<float>(stateField<double>(world(), name) * stateField<double>(world(), "vibration"));
    };
    const float heavy = shaking("rumble");
    const bool alike = stateField<double>(world(), "rumbleFine") < 0;
    Buttons::rumble({.heavy = heavy,
                     .fine = alike ? heavy : shaking("rumbleFine"),
                     .triggers = shaking("rumbleTriggers")});
    done_ = stateField<bool>(world(), "quit");
  }

  void draw(Extent size, float part) {
    if (stopped_) {
      std::this_thread::sleep_for(std::chrono::milliseconds(16));
    } else {
      // Com o inspetor aberto, a pessoa pode mudar um campo entre dois passos.
      const bool steady = drawn_ == world().frame() && !inspector_.isOpen() && !touched_;
      accept(on_.picture.draw(world(), size, part, steady));
      drawn_ = world().frame();
      touched_ = false;
      if (const std::string& title = on_.picture.title(); title != title_) on_.window.name(title_ = title);
    }
  }

  Parts on_;
  Trace trace_;
  Navigator navigator_;
  Inspector inspector_;
  std::set<std::string> waiting_;               // mudaram, mas um deles ainda não serve
  std::string title_;                           // o que a janela mostra; vazio: o nome da pasta
  std::vector<std::byte> rescue_;               // de até um segundo atrás
  std::chrono::steady_clock::time_point next_;  // a hora do próximo quadro, com frameLimit
  std::uint64_t drawn_ = 0;                     // o passo do último desenho
  bool touched_ = true;                         // o mundo ou os arquivos mudaram sem dar um passo
  bool stopped_ = false;                        // espera um arquivo mudar
  bool halfway_ = false;                        // o mundo ficou no meio de um passo
  bool done_ = false;
  std::optional<Error> fatal_;
};

// Uma fita, ou uma partida com fim marcado, um passo por quadro.
Result<void> show(const Options& options, Folder& folder, Window& window, Session& session, Picture& picture,
                  Sound& sound, std::uint64_t end) {
  Loader loader(session.game, &picture, &sound, folder);
  Navigator navigator;
  while (Window::poll(true)) {
    const World& world = session.game.world();
    const Extent size = window.pixels();
    const bool last = world.frame() >= end;
    if (last && !options.shot.empty()) {
      return picture.save(world, size.width == 0 ? options.size : size, options.shot);
    }
    if (size.width > 0) {
      if (auto done = picture.draw(world, size); !done) return done;
    }
    if (last) return {};
    const bool live = options.tape.empty();  // com fita, os botões não interferem
    auto done =
        live ? session.game.step(navigator.read(session.game, picture.screens(), window)) : step(session);
    if (!done) return done;
    loader.follow();
    if (auto followed = picture.follow(session.game); !followed) return followed;
    if (auto heard = sound.follow(world); !heard) return heard;
  }
  return {};
}

}  // namespace

Result<void> runWindow(const Options& options) {
  Folder folder(options.game, options.packed);
  // Com fita ou fim marcado, a partida precisa ser sempre a mesma: só usa os dados que pedirem.
  const bool fixed = options.steps || !options.tape.empty();
  auto keeper =
      Keeper::open(options.player.empty() && !fixed ? Window::playerFolder(folder.name()) : options.player);
  if (!keeper) return std::unexpected(keeper.error());
  auto session = openSession(options, folder, keeper->data());
  if (!session) return std::unexpected(session.error());
  auto window = Window::open(folder.name(), options.size);
  if (!window) return std::unexpected(window.error());
  if (const auto png = folder.read("icon.png")) {
    const auto icon = readPng(std::as_bytes(std::span(*png)));
    if (!icon) return std::unexpected(Error{icon.error().message, "icon.png"});
    window->icon(*icon);
  }
  Game& game = session->game;
  if (!options.packed) putTypes(folder, game);
  keeper->applyButtons(game);
  auto picture = Picture::open(options, folder, game.wave(), &*window, handsOf(game));
  if (!picture) return std::unexpected(picture.error());
  Sound sound([&folder](const std::string& name) { return folder.read(name); }, !options.silent);
  if (session->end) return show(options, folder, *window, *session, *picture, sound, *session->end);
  Loader loader(game, &*picture, &sound, folder);
  return Live({.options = options,
               .folder = folder,
               .keeper = *keeper,
               .window = *window,
               .session = *session,
               .picture = *picture,
               .sound = sound,
               .loader = loader})
      .run();
}

}  // namespace adam
