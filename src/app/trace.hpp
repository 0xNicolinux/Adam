#pragma once
#include <chrono>
#include <map>
#include <string>
#include <vector>

#include "app/picture.hpp"
#include "base/error.hpp"
#include "base/meter.hpp"
#include "jogo/game.hpp"

namespace adam {

// O diário de --trace: um JSON por quadro com quanto levou cada parte dele. Uma média esconde o tranco de um
// quadro só; aqui ele aparece, com o culpado do lado.
class Trace {
 public:
  explicit Trace(std::string file) : file_(std::move(file)) {}
  [[nodiscard]] bool wanted() const { return !file_.empty(); }
  // O que quem chama faz fora do desenho e do passo: "foto da partida", "arquivos"…
  [[nodiscard]] Meter& meter() { return meter_; }
  // Fecha o quadro que acabou de ser mostrado.
  void frame(const Game& game, const Picture& picture);
  [[nodiscard]] Result<void> save() const;

 private:
  void add(std::string& line, const Meter& meter, const std::string& from);
  std::string file_, text_;
  Meter meter_;
  std::map<std::string, double> known_;  // a soma de cada parte até o quadro passado
  std::chrono::steady_clock::time_point last_ = std::chrono::steady_clock::now();
};

}  // namespace adam
