#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <unordered_map>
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
#include "render/shrink.hpp"
#include "render/timeline.hpp"
#include "render/water.hpp"

namespace adam {

// Lê um arquivo da pasta do jogo. Quem conhece o disco é o app.
using ReadAsset = std::function<Result<std::string>(const std::string& name)>;

// Qual etapa mostrar. As outras servem para conferir de onde vem um defeito.
enum class Show : std::uint8_t { tones, shapes, surfaces, shadows };

struct DrawOptions {
  Show show = Show::tones;
  // Lado da imagem calculada em relação ao da mostrada: abaixo de 1, o antisserrilhado a amplia.
  float scale = 1;
  // Entre o passo anterior, 0, e o mais novo, 1.
  float part = 1;
};

// Desenha o estado de uma partida. Só lê: a partida é a mesma com ou sem ele. Cada imagem depende das
// anteriores, porque o antisserrilhado as soma.
class Renderer {
 public:
  // wave é a forma da onda do jogo, se houver. Só é lida aqui.
  static Result<Renderer> open(Gpu& gpu, ReadAsset read, const WaveShape* wave);

  // Um quadro do tamanho dado, na janela e em capture, se houver.
  Result<void> draw(const World& world, Extent size, const DrawOptions& options, Image* capture = nullptr);

 private:
  struct LoadedModel {
    BufferId vertices, indices;
    std::uint32_t indexCount = 0;
  };

  Renderer(Gpu& gpu, ReadAsset read) : gpu_(&gpu), read_(std::move(read)) {}
  Result<const LoadedModel*> model(const std::string& name);
  Result<TextureId> texture(const std::string& name, Meaning meaning);
  Result<void> addLooks(const Scene& scene, FrameInput& input);
  Result<FrameInput> prepare(const Scene& scene, Extent size, Show show);
  // As passadas da cena. inside é o tamanho em que ela é calculada.
  SceneTextures addScene(Graph& graph, const FrameInput& input, Extent inside, GraphTexture atlas);
  void remember(const Scene& scene, const FrameInput& input);

  Gpu* gpu_;
  ReadAsset read_;
  PipelineId shadows_, surfaces_, sky_, temporal_, tones_;
  std::optional<WaterMesh> water_;
  WaterPipelines waterPasses_;
  std::map<std::string, LoadedModel> models_;
  std::map<std::pair<std::string, Meaning>, TextureId> textures_;

  // O que atravessa os quadros.
  Timeline timeline_;
  struct Before {
    PastFrame frame;
    View view;
    std::unordered_map<std::uint32_t, Look> looks;
  };
  std::optional<Before> before_;  // o que foi desenhado por último
  Extent size_;                   // das imagens guardadas; zero se não há
  std::size_t drawn_ = 0;
};

}  // namespace adam
