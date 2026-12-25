#include "app/play.hpp"

#include <algorithm>
#include <chrono>
#include <expected>

#include "app/options.hpp"
#include "app/picture.hpp"
#include "app/session.hpp"
#include "base/error.hpp"
#include "base/image.hpp"
#include "plataforma/window.hpp"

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

}  // namespace

Result<void> runWindow(const Options& options) {
  auto session = openSession(options);
  if (!session) return std::unexpected(session.error());
  const auto window = Window::open("Adam", options.size);
  if (!window) return std::unexpected(window.error());
  if (auto done = session->game.checkControls(Window::isKey); !done) return done;
  auto picture = Picture::open(options, session->game.wave(), &*window);
  if (!picture) return std::unexpected(picture.error());

  const bool live = options.tape.empty();  // com fita, o teclado não interfere
  Clock clock;
  while (Window::poll()) {
    const Extent size = window->pixels();
    const bool last = session->end && session->game.world().frame() >= *session->end;
    if (last && !options.shot.empty()) {
      return picture->save(session->game.world(), size.width == 0 ? options.size : size, options.shot);
    }
    if (size.width > 0) {
      if (auto done = picture->draw(session->game.world(), size, session->end ? 1 : clock.part()); !done)
        return done;
    }
    if (last) return {};
    for (int left = session->end ? 1 : clock.steps(); left > 0; --left) {
      auto done = live ? session->game.step(session->game.input(Window::held)) : step(*session);
      Window::forgetTaps();
      if (!done) return done;
    }
  }
  return {};
}

}  // namespace adam
