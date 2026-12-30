// Quanto cada quadro ocupa a CPU enquanto as cenas de uma fase abrem e fecham, em ritmo de jogo. Não entra na
// suíte: o tempo depende da máquina.
//   cmake --build build/release --target medida_passagem
//   build/release/medida_passagem tests/jogos/vale 1000 [sozinha]     sozinha: sem adiantar nada
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <ratio>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "app/folder.hpp"
#include "app/loader.hpp"
#include "app/options.hpp"
#include "app/picture.hpp"
#include "app/session.hpp"
#include "interface/interface.hpp"

int main(int count, char** words) {
  using Clock = std::chrono::steady_clock;
  if (count < 3) return 1;
  adam::Options options;
  options.game = words[1];
  options.size = {.width = 640, .height = 360};  // a placa folga: o que se mede é a CPU
  options.steps = std::strtoull(words[2], nullptr, 10);
  adam::Folder folder(options.game);
  auto session = adam::openSession(options, folder, {});
  if (!session) return std::fprintf(stderr, "%s\n", session.error().text().c_str()), 1;
  auto picture = adam::Picture::open(options, folder, nullptr, nullptr, adam::Interface::Hands{});
  if (!picture) return std::fprintf(stderr, "%s\n", picture.error().text().c_str()), 1;
  std::optional<adam::Loader> loader;
  if (count == 3) loader.emplace(session->game, &*picture, nullptr, folder);
  std::vector<std::pair<double, std::uint64_t>> times;
  auto next = Clock::now();
  while (session->game.world().frame() < *options.steps) {
    const auto begin = Clock::now();
    auto done = adam::step(*session);
    if (done && loader) loader->follow();
    if (done) done = picture->follow(session->game);
    if (done) done = picture->draw(session->game.world(), options.size);
    if (!done) return std::fprintf(stderr, "%s\n", done.error().text().c_str()), 1;
    times.emplace_back(std::chrono::duration<double, std::milli>(Clock::now() - begin).count(),
                       session->game.world().frame());
    next = std::max(next + std::chrono::microseconds(16667), Clock::now());
    std::this_thread::sleep_until(next);
  }
  times.erase(times.begin(), times.begin() + 10);  // a abertura
  std::ranges::sort(times);
  std::printf("mediana %.2f ms; os piores:", times[times.size() / 2].first);
  for (std::size_t i = times.size() - 5; i < times.size(); ++i)
    std::printf(" %.2f (quadro %d)", times[i].first, static_cast<int>(times[i].second));
  std::printf("\n");
  return 0;
}
