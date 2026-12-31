#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/error.hpp"
#include "base/meter.hpp"
#include "base/stock.hpp"
#include "gpu/gpu.hpp"
#include "gpu/types.hpp"
#include "render/frame_data.hpp"

namespace adam {

// Um shader do jogo compilado, em SPIR-V. Vazio: o arquivo não define funções para aquilo.
struct GameShader {
  std::vector<std::uint32_t> surfaces, shadows, blocks, screens;
  float bendReach = 0.5F;  // até onde bend() leva um vértice, em metros
  bool cuts = false;       // surface() pode abrir furos no objeto
  bool bends = false;      // define bend()
};
// Compila um .slang da pasta do jogo, em qualquer thread. Quem conhece o compilador é o app.
using MakeShader = std::function<Result<GameShader>(const std::string& name)>;

// Os shaders do jogo na placa. Um que ninguém adiantou é compilado na primeira vez em que aparece.
class Customs {
 public:
  Customs(Gpu& gpu, MakeShader make) : gpu_(&gpu), make_(std::move(make)) {}

  // Adianta um shader, em qualquer thread. Um erro volta quando ele for usado.
  void prepare(const std::string& name) {
    ready_->prepare(name, [&] { return load(name); });
  }

  // Para desenhar objetos. O endereço vale até o fechamento. O nome vazio é o shader da engine: nulo.
  Result<const GamePipelines*> object(const std::string& name);
  // Para o acabamento da imagem.
  Result<PipelineId> screen(const std::string& name);
  // Um .slang mudou, com as outras threads paradas. Refaz todos, porque um pode incluir o outro; se um não
  // servir, o antigo continua.
  Result<void> renew();
  // Os que um quadro teve de esperar compilar.
  [[nodiscard]] const Meter& late() const { return late_; }

 private:
  struct Loaded {
    std::optional<GamePipelines> object;
    std::optional<PipelineId> screen;
    std::optional<Error> failed;  // para não compilar de novo a cada quadro
  };
  Loaded& find(const std::string& name);
  [[nodiscard]] Result<Loaded> load(const std::string& name) const;

  Gpu* gpu_;
  Meter late_;
  MakeShader make_;
  std::unique_ptr<Stock<std::string, Loaded>> ready_ = std::make_unique<Stock<std::string, Loaded>>();
  std::map<std::string, Loaded> loaded_;  // os que já apareceram
};

}  // namespace adam
