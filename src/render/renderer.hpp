#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "base/error.hpp"
#include "base/image.hpp"
#include "base/meter.hpp"
#include "estado/model.hpp"
#include "estado/wave.hpp"
#include "estado/world.hpp"
#include "gpu/gpu.hpp"
#include "gpu/types.hpp"
#include "render/assets.hpp"
#include "render/customs.hpp"
#include "render/frame_data.hpp"
#include "render/lamp_shadows.hpp"
#include "render/looks.hpp"
#include "render/overlay.hpp"
#include "render/passes/passes.hpp"
#include "render/pipelines.hpp"
#include "render/quality.hpp"
#include "render/scene.hpp"
#include "render/stir.hpp"
#include "render/timeline.hpp"
#include "render/water.hpp"

namespace adam {

// Qual etapa mostrar. As outras servem para conferir de onde vem um defeito.
enum class Show : std::uint8_t { tones, shapes, surfaces, occlusion, bounce, mirrors, shadows };

struct DrawOptions {
  Show show = Show::tones;
  Quality quality = qualityOf(Preset::high);
  // Entre o passo anterior, 0, e o mais novo, 1.
  float part = 1;
  bool steady = false;               // o mundo é o do último desenho: não é lido de novo
  const Overlay* overlay = nullptr;  // a interface, se houver
};

// Uma imagem da interface pronta para Renderer::keep(). Leva vários milissegundos, e qualquer thread pode
// chamar.
[[nodiscard]] std::vector<Image> overlayLevels(Image image);

// Desenha o estado de uma partida. Só lê: a partida é a mesma com ou sem ele. Cada imagem depende das
// anteriores, porque o antisserrilhado as soma.
class Renderer {
 public:
  // wave é a forma da onda do jogo, se houver. Só é lida aqui.
  static Result<Renderer> open(Gpu& gpu, Assets assets, Customs customs, const WaveShape* wave);

  // Um arquivo do jogo mudou no disco. Se o novo não servir, o antigo continua.
  Result<void> renew(const std::string& name) {
    still_ = {};
    return name.ends_with(".slang") ? customs_.renew() : assets_.renew(name);
  }
  // A próxima imagem não vem logo depois da última: começa a soma de novo.
  void forget() {
    before_.reset();
    size_ = litSize_ = {};
    still_ = {};
    misted_ = 0;
    measured_ = 0;
  }
  // Quanto os modelos e as imagens podem ocupar na placa, em bytes, e quanto ocupam.
  void limit(std::size_t bytes) { assets_.limit(bytes); }
  [[nodiscard]] std::size_t held() const { return assets_.held(); }
  // Para adiantar o carregamento de outras threads.
  [[nodiscard]] Preparer& preparer() { return assets_.preparer(); }
  void prepareShader(const std::string& name) { customs_.prepare(name); }
  // A onda mudou. Só para jogos que já abriram com uma.
  Result<void> reshape(const WaveShape& wave);

  // As imagens da interface. A que sai só some depois do próximo quadro, que ainda pode usá-la.
  // levels: a imagem e, se ela puder aparecer menor, as versões menores, com as cores já multiplicadas pelo
  // alfa.
  Result<OverlayImage> keep(const std::vector<Image>& levels);
  void drop(OverlayImage image) { dropped_.push_back(image); }

  // Quanto o processador leva para montar cada quadro.
  [[nodiscard]] const Meter& meter() const { return meter_; }
  // O que atrasou um quadro porque ninguém adiantou, pelo nome do arquivo.
  [[nodiscard]] const Meter& lateFiles() const { return assets_.late(); }
  [[nodiscard]] const Meter& lateShaders() const { return customs_.late(); }

  // Um quadro do tamanho dado, na janela e em capture, se houver.
  Result<void> draw(const World& world, const Followed& followed, Extent size, const DrawOptions& options,
                    Image* capture = nullptr);

 private:
  Renderer(Gpu& gpu, Assets assets, Customs customs)
      : gpu_(&gpu), assets_(std::move(assets)), customs_(std::move(customs)) {}
  Result<FrameInput> prepare(const Scene& scene, Extent size, const DrawOptions& options);
  // As passadas da cena. size é o da imagem mostrada, e inside é o tamanho em que ela é calculada.
  SceneTextures addScene(Graph& graph, const Scene& scene, FrameInput& input, Extent size, Extent inside,
                         const ShadowMaps& maps, Show show);
  // Da luz às cores da tela, com o acabamento da cena.
  GraphTexture addFinish(Graph& graph, const Scene& scene, Extent size, GraphTexture light, Finish finish);
  // Soma a cena aos quadros anteriores: o antisserrilhado. fresh: eles não servem.
  GraphTexture addSum(Graph& graph, const FrameInput& input, const SceneTextures& drawn, Extent size,
                      std::array<float, 2> jitter, bool fresh);
  // A imagem com o shader do jogo por cima, se a cena pede um.
  // A cena deste instante, no que a predefinição gráfica deixa.
  Result<Scene> see(const World& world, const Followed& followed, const DrawOptions& options);
  Result<GraphTexture> addOwnScreen(Graph& graph, const ScreenLook& look, const FrameInput& input,
                                    Extent size, GraphTexture image, GraphTexture depth);
  void remember(const Scene& scene, const FrameInput& input);
  // Se a cena está parada e já assentou, só a interface é desenhada, por cima da última imagem dela.
  bool rests(const World& world, Extent window, const DrawOptions& options);
  Result<void> finish(Graph& graph, std::optional<GraphTexture> image, Extent window,
                      const DrawOptions& options, Image* capture);
  Result<void> release();

  Gpu* gpu_;
  Meter meter_;
  std::vector<OverlayImage> dropped_;
  Assets assets_;
  Customs customs_;
  TextureId noise_, ripples_;
  Pipelines pipelines_;
  std::optional<WaterMesh> water_;

  // O que atravessa os quadros.
  Timeline timeline_;
  struct Before {
    PastFrame frame;
    View view;
    KnownLooks looks;
    KnownLight light;
  };
  std::optional<Before> before_;  // o que foi desenhado por último
  Extent size_;                   // das imagens guardadas; zero se não há
  std::size_t drawn_ = 0;
  std::uint32_t misted_ = 0;  // quantos quadros a neblina já soma
  // As vistas do sol que estão na placa. As largas só são refeitas de vez em quando.
  std::array<std::optional<ShadowViewData>, sunViews> sunViews_;
  std::uint32_t sunSide_ = 0;
  LampShadows lampShadows_;
  std::array<std::optional<Vec3>, lampSlots> lampPlaces_;
  bool clouded_ = false;      // o ruído das nuvens está na placa desde o último quadro
  float stirred_ = 0;         // 1 se a luz acabou de mudar; volta a 0 em alguns quadros
  std::size_t lit_ = 0;       // quantas vezes a luz rebatida foi calculada
  std::size_t gridded_ = 0;   // e quantas a dos blocos dela
  Extent litSize_;            // e para que tamanho de imagem
  std::size_t measured_ = 0;  // quadros seguidos em que a claridade média foi medida
  double seconds_ = 0;        // a hora do último quadro
  // A última imagem da cena, sem a interface, e há quantos quadros ela está parada.
  struct Still {
    std::string image;
    Extent window, size;
    Quality quality;
    Vec3 eye;
    unsigned frames = 0;
    bool held = false;  // o último quadro foi só dela
  };
  Still still_;
};

}  // namespace adam
