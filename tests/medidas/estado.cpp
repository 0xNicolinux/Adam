// Quanto custa o script ler e escrever o estado. Não entra na suíte: o tempo depende da máquina.
//   cmake --build build/release --target medida_estado && build/release/medida_estado
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ratio>
#include <string>
#include <vector>

#include "jogo/game.hpp"

namespace {

double median(const std::string& body) {
  const adam::GameSource source{
      .components = "return { body = { at = vector.zero, speed = vector.one, hp = 100, age = 0 } }",
      .rules = "return { start = function() for _ = 1, 5000 do spawn('body') end end,\nstep = function()\n" +
               body + "\nend }"};
  auto game = adam::Game::start(source, 1);
  if (!game) {
    std::fprintf(stderr, "%s\n", game.error().text().c_str());
    return -1;
  }
  std::vector<double> times;
  for (int i = 0; i < 600; ++i) {
    const auto begin = std::chrono::steady_clock::now();
    if (!game->step({})) return -1;
    times.push_back(
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count());
  }
  std::ranges::sort(times);
  return times[times.size() / 2];
}

}  // namespace

int main() {
  std::printf("5.000 objetos, mediana de 600 passos\n");
  std::printf("  passo vazio                    %.3f ms\n", median(""));
  std::printf("  percorrer a lista              %.3f ms\n", median("for _, e in each('body') do end"));
  std::printf("  mover: 2 leituras, 1 escrita   %.3f ms\n",
              median("for _, e in each('body') do e.at += e.speed end"));
  std::printf("  mais: 4 leituras, 3 escritas   %.3f ms\n",
              median("for _, e in each('body') do e.at += e.speed e.age += 1 e.hp -= 0.01 end"));
}
