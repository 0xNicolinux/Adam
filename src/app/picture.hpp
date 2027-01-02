#pragma once
#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "app/folder.hpp"
#include "app/opening.hpp"
#include "app/options.hpp"
#include "app/pacer.hpp"
#include "base/error.hpp"
#include "base/image.hpp"
#include "base/meter.hpp"
#include "estado/wave.hpp"
#include "estado/world.hpp"
#include "gpu/gpu.hpp"
#include "gpu/types.hpp"
#include "interface/interface.hpp"
#include "jogo/figures.hpp"
#include "jogo/game.hpp"
#include "jogo/sparks.hpp"
#include "plataforma/window.hpp"
#include "render/preparer.hpp"
#include "render/renderer.hpp"

namespace adam {

// A placa e o desenho de um jogo, com ou sem janela. A captura e a janela passam por aqui.
class Picture {
 public:
  // A pasta precisa durar mais que o desenho. hands diz às telas o que está na mão de quem joga.
  static Result<Picture> open(const Options& options, Folder& folder, const WaveShape* wave,
                              const Window* window, Interface::Hands hands);

  // Um arquivo do jogo mudou no disco. Se o novo não servir, o antigo continua.
  Result<void> renew(const std::string& name);
  [[nodiscard]] Preparer& preparer() { return renderer_.preparer(); }
  void prepareShader(const std::string& name) { renderer_.prepareShader(name); }
  Result<void> reshape(const WaveShape& wave) { return renderer_.reshape(wave); }

  // Acompanha cada passo da partida, desenhado ou não: cabelo e roupa dependem do passo anterior.
  Result<void> follow(const Game& game);
  // part: em que ponto entre o passo anterior, 0, e o mais novo, 1. steady: desde o último desenho ninguém
  // mexeu no mundo, e o que foi lido dele ainda vale.
  Result<void> draw(const World& world, Extent size, float part = 1, bool steady = false) {
    how_.part = part;
    how_.steady = steady;
    return show(world, size, nullptr);
  }
  // Espera a hora de ler os botões.
  Result<void> ready() { return gpu_->ready(); }
  [[nodiscard]] bool lost() const { return gpu_->lost(); }
  // Cada imagem soma as anteriores: antes da que vai ser gravada, desenha tantas para ela sair como na
  // janela.
  static constexpr int leadIn = 16;
  Result<void> settle(const World& world, Extent size);
  // Põe a abertura da Adam por cima do jogo, neste quadro dela, ou a tira.
  Result<void> cover(std::optional<float> time);
  // Desenha e grava o que foi mostrado.
  Result<void> save(const World& world, Extent size, const std::string& file);
  [[nodiscard]] Result<void> printTimes(const Meter& steps) const;
  // Para o inspetor: o que o processador e a placa levam, o tamanho calculado e os MB dos modelos e imagens.
  [[nodiscard]] const Meter& meter() const { return meter_; }
  [[nodiscard]] std::vector<PassTime> passes() const { return gpu_->recentTimes(); }
  [[nodiscard]] const Meter& drawing() const { return renderer_.meter(); }
  [[nodiscard]] const Meter& sending() const { return gpu_->meter(); }
  [[nodiscard]] const Renderer& renderer() const { return renderer_; }
  [[nodiscard]] double gpuTime() const { return gpu_->lastFrame(); }
  [[nodiscard]] float scale() const { return how_.quality.scale; }
  [[nodiscard]] double held() const { return static_cast<double>(renderer_.held()) / 1048576; }
  [[nodiscard]] Interface& screens() { return *screens_; }

  // O nome do jogo na língua em uso: o texto "title". Vazio se não há.
  [[nodiscard]] const std::string& title() const { return title_; }

 private:
  std::string title_;
  Picture(std::unique_ptr<Gpu> gpu, std::unique_ptr<Figures> figures, Renderer renderer,
          std::unique_ptr<Interface> screens, DrawOptions how, Folder& folder, bool live, bool paced,
          std::optional<std::uint64_t> scale)
      : gpu_(std::move(gpu)),
        figures_(std::move(figures)),
        renderer_(std::move(renderer)),
        screens_(std::move(screens)),
        how_(how),
        folder_(&folder),
        live_(live),
        pacer_(paced ? std::optional<Pacer>(Pacer{}) : std::nullopt),
        scale_(scale) {}
  Result<void> show(const World& world, Extent size, Image* capture);
  // A qualidade deste quadro: a que a pessoa escolheu ou a que a placa aguenta.
  Result<void> choose(const World& world);
  // Põe nas telas os textos da língua escolhida; sem escolha, a do sistema, ou a primeira.
  Result<void> speak(const World& world);

  // O renderer guarda o endereço dos dois.
  std::unique_ptr<Gpu> gpu_;
  std::unique_ptr<Figures> figures_;
  std::unique_ptr<Sparks> sparks_ = std::make_unique<Sparks>();
  Renderer renderer_;
  std::unique_ptr<Interface> screens_;
  DrawOptions how_;
  Meter meter_;
  Folder* folder_;
  bool live_;         // há uma pessoa do outro lado
  bool raw_ = false;  // grava as imagens sem comprimir
  std::optional<Pacer> pacer_;
  std::optional<std::uint64_t> scale_;  // a de --scale, que vale mais que as outras
  double usual_ = 0;                    // de um quadro ao outro, em média, em milissegundos
  std::chrono::steady_clock::time_point measured_;
  std::chrono::steady_clock::time_point shown_;  // quando o último quadro foi pedido
  std::optional<std::string> spoken_;
  std::optional<Opening> opening_;
  float time_ = 0;  // dela
};

}  // namespace adam
