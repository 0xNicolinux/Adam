#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "base/error.hpp"
#include "base/image.hpp"
#include "base/meter.hpp"
#include "gpu/graph.hpp"
#include "gpu/types.hpp"
#include "plataforma/window.hpp"

namespace adam {

struct GpuOptions {
  const Window* window = nullptr;  // sem janela, desenha só para capturas
  bool times = false;              // mede cada passada
  bool validate = false;           // liga a validação do Vulkan; qualquer aviso vira erro
  bool rays = true;                // usa os raios da placa, se ela os tem
};

// Uma imagem comprimida, ou em Format::hdr, e cada metade seguinte dela, até um ponto só.
struct PackedImage {
  Format format = Format::packedColor;
  Extent extent;
  std::vector<std::uint8_t> bytes;
};
constexpr std::size_t packedBlock = 16;
[[nodiscard]] std::size_t packedBytes(Extent extent);

// Uma imagem ou uma lista de bytes já em memória que a placa enxerga: só falta a cópia, que é rápida.
class Staged {
 public:
  [[nodiscard]] std::size_t size() const;

 private:
  friend class Gpu;
  struct Data;
  using Known = std::shared_ptr<const Data>;
  Known data_;
};

// A placa de vídeo. É a única porta para o Vulkan.
class Gpu {
 public:
  static Result<Gpu> open(const GpuOptions& options);
  Gpu(Gpu&&) noexcept;
  Gpu& operator=(Gpu&&) noexcept;
  ~Gpu();

  [[nodiscard]] const std::string& name() const;
  // Quanta memória a placa tem para a engine, em bytes.
  [[nodiscard]] std::size_t memory() const;

  // Vivem até release() ou o fim do programa.
  // levels: a imagem e, se houver, cada metade seguinte dela, para quando ela aparecer pequena.
  Result<TextureId> texture(std::span<const Image> levels);
  Result<BufferId> buffer(std::span<const std::byte> bytes);
  // A parte demorada das duas de cima, que qualquer thread pode adiantar. O resto é da principal.
  [[nodiscard]] Result<Staged> stage(std::span<const Image> levels) const;
  [[nodiscard]] Result<Staged> stage(const PackedImage& image) const;
  [[nodiscard]] Result<Staged> stage(std::span<const std::byte> bytes) const;
  Result<TextureId> texture(const Staged& staged);
  Result<BufferId> buffer(const Staged& staged);
  // Se a placa segue raios. Só então valem solid() e Pass::raise.
  [[nodiscard]] bool traces() const;
  // A forma de uma malha que já está na placa. É montada no próximo quadro.
  Result<SolidId> solid(const SolidSpec& spec);
  // Quantos bytes ela ocupa.
  [[nodiscard]] std::size_t size(SolidId solid) const;
  // Um de cada, na mesma ordem. O driver compila os shaders ao criá-los, e aqui vários vão ao mesmo tempo.
  // Qualquer thread pode pedir.
  Result<std::vector<PipelineId>> pipelines(std::span<const PipelineSpec> specs);
  // A memória volta quando a placa parar de usar. O número pode ser dado a outra coisa depois.
  Result<void> release(TextureId texture);
  Result<void> release(BufferId buffer);
  Result<void> release(SolidId solid);

  // Roda o plano e mostra output, uma imagem Format::color, na janela, se houver. Sem output, só roda:
  // serve para preparar as imagens que atravessam os quadros. Com capture,
  // copia o que foi mostrado: na janela, a imagem lida é a que foi entregue ao sistema.
  Result<void> draw(const Graph& graph, std::optional<GraphTexture> output, Image* capture = nullptr);

  // Espera a placa soltar o que o próximo quadro vai usar. Os botões são lidos depois disto: quanto mais
  // perto do desenho, menos a tela demora a responder.
  Result<void> ready();
  // A placa caiu: nada mais será desenhado, e o último erro diz o que o driver contou.
  [[nodiscard]] bool lost() const;

  // Se cada imagem espera a tela terminar a anterior. Vale do próximo quadro em diante.
  void sync(bool wanted);
  // Quanto a placa levou no último quadro que terminou, em milissegundos; 0 se não mediu.
  [[nodiscard]] double lastFrame() const;
  // Quanto o processador leva em cada parte do envio, com as esperas.
  [[nodiscard]] const Meter& meter() const;
  // Os tempos medidos até aqui, se GpuOptions::times os pediu.
  [[nodiscard]] Result<std::vector<PassTime>> times() const;
  // O mesmo, sem esperar o que ainda está sendo desenhado.
  [[nodiscard]] std::vector<PassTime> recentTimes() const;

 private:
  struct Impl;
  explicit Gpu(std::unique_ptr<Impl> impl);
  std::unique_ptr<Impl> impl_;
};

}  // namespace adam
