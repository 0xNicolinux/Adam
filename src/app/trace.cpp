#include "app/trace.hpp"

#include <chrono>
#include <format>
#include <ratio>
#include <span>
#include <string>
#include <utility>

#include "app/files.hpp"
#include "app/picture.hpp"
#include "base/error.hpp"
#include "base/meter.hpp"
#include "estado/world.hpp"
#include "gpu/types.hpp"
#include "jogo/game.hpp"

namespace adam {
namespace {

// Menos que isto não explica tranco nenhum e só engorda o arquivo.
constexpr double tiny = 0.02;

}  // namespace

void Trace::add(std::string& line, const Meter& meter, const std::string& from) {
  for (const Meter::Cost& cost : meter.costs()) {
    double& before = known_[from + cost.name];
    const double went = cost.all - std::exchange(before, cost.all);
    // Jogar as regras de novo começa outro cronômetro.
    if (went >= tiny) line += std::format(R"(,"{}{}":{:.2f})", from, cost.name, went);
  }
}

void Trace::frame(const Game& game, const Picture& picture) {
  if (!wanted()) return;
  const auto now = std::chrono::steady_clock::now();
  const std::chrono::duration<double, std::milli> went = now - std::exchange(last_, now);
  std::string line =
      std::format(R"({{"quadro":{},"ms":{:.2f},"placa":{:.2f},"escala":{:.2f},"MB":{:.0f})",
                  game.world().frame(), went.count(), picture.gpuTime(), picture.scale(), picture.held());
  add(line, meter_, "");
  add(line, game.meter(), "passo: ");
  add(line, picture.meter(), "");
  add(line, picture.drawing(), "desenho: ");
  add(line, picture.sending(), "envio: ");
  add(line, picture.renderer().lateFiles(), "tarde: ");
  add(line, picture.renderer().lateShaders(), "tarde: ");
  for (const PassTime& pass : picture.passes()) {
    if (pass.latest >= tiny) line += std::format(R"(,"placa: {}":{:.2f})", pass.name, pass.latest);
  }
  text_ += line + "}\n";
}

Result<void> Trace::save() const {
  if (!wanted()) return {};
  return writeFile(pathOf(file_), file_, std::as_bytes(std::span(text_)));
}

}  // namespace adam
