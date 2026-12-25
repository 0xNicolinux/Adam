#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>

#include "base/error.hpp"
#include "base/image.hpp"
#include "estado/wave.hpp"
#include "estado/world.hpp"
#include "gpu/gpu.hpp"
#include "gpu/types.hpp"
#include "render/frame_data.hpp"
#include "render/passes/passes.hpp"
#include "render/scene.hpp"
#include "render/water.hpp"

namespace adam {

// Lê um arquivo da pasta do jogo. Quem conhece o disco é o app.
using ReadAsset = std::function<Result<std::string>(const std::string& name)>;

// Qual etapa mostrar. As outras servem para conferir de onde vem um defeito.
enum class Show : std::uint8_t { tones, shapes, surfaces, shadows };

// Desenha o estado de uma partida. Só lê: a partida é a mesma com ou sem ele.
class Renderer {
 public:
  // wave é a forma da onda do jogo, se houver. Só é lida aqui.
  static Result<Renderer> open(Gpu& gpu, ReadAsset read, const WaveShape* wave);

  // Um quadro do tamanho dado, na janela e em capture, se houver.
  Result<void> draw(const World& world, Extent size, Show show = Show::tones, Image* capture = nullptr);

 private:
  struct LoadedModel {
    BufferId vertices, indices;
    std::uint32_t indexCount = 0;
  };

  Renderer(Gpu& gpu, ReadAsset read) : gpu_(&gpu), read_(std::move(read)) {}
  Result<const LoadedModel*> model(const std::string& name);
  Result<TextureId> texture(const std::string& name);
  Result<void> addLooks(const Scene& scene, FrameInput& input);

  Gpu* gpu_;
  ReadAsset read_;
  PipelineId shadows_, surfaces_, sky_, tones_;
  std::optional<WaterMesh> water_;
  WaterPipelines waterPasses_;
  std::map<std::string, LoadedModel> models_;
  std::map<std::string, TextureId> textures_;
};

}  // namespace adam
