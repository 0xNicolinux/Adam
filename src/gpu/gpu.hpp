#pragma once
#include <cstddef>
#include <memory>
#include <span>
#include <string>

#include "base/error.hpp"
#include "base/image.hpp"
#include "gpu/graph.hpp"
#include "gpu/types.hpp"
#include "plataforma/window.hpp"

namespace adam {

struct GpuOptions {
  const Window* window = nullptr;  // sem janela, desenha só para capturas
  bool validate = false;           // liga a validação do Vulkan; qualquer aviso vira erro
};

// A placa de vídeo. É a única porta para o Vulkan.
class Gpu {
 public:
  static Result<Gpu> open(const GpuOptions& options);
  Gpu(Gpu&&) noexcept;
  Gpu& operator=(Gpu&&) noexcept;
  ~Gpu();

  [[nodiscard]] const std::string& name() const;

  // Vivem até o fim do programa.
  Result<TextureId> texture(const Image& image);
  Result<BufferId> buffer(std::span<const std::byte> bytes);
  Result<PipelineId> pipeline(const PipelineSpec& spec);

  // Roda o plano e mostra output, uma imagem Format::color, na janela, se houver. Com capture,
  // copia o que foi mostrado: na janela, a imagem lida é a que foi entregue ao sistema.
  Result<void> draw(const Graph& graph, GraphTexture output, Image* capture = nullptr);

 private:
  struct Impl;
  explicit Gpu(std::unique_ptr<Impl> impl);
  std::unique_ptr<Impl> impl_;
};

}  // namespace adam
