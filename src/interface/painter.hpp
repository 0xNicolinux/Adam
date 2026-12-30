#pragma once
#include <RmlUi/Core/Filter.h>
#include <RmlUi/Core/RenderInterface.h>
#include <RmlUi/Core/Types.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/asset.hpp"
#include "base/error.hpp"
#include "base/image.hpp"
#include "estado/world.hpp"
#include "interface/interface.hpp"
#include "interface/shelf.hpp"
#include "render/overlay.hpp"
#include "render/renderer.hpp"

namespace adam {

// Recebe os desenhos do RmlUi e os anota em um Overlay, que o renderer pinta depois.
class Painter final : public Rml::RenderInterface {
 public:
  explicit Painter(ReadAsset read) : read_(std::move(read)) {}

  // As fotos que devem existir, pelo nome, e o objeto de cada uma. As novas são tiradas em begin().
  struct WantedStill {
    EntityId id;
    bool kept = false;
  };
  void wantStills(const std::map<std::string, WantedStill>& wanted);
  [[nodiscard]] std::vector<TakenStill> takeStills() { return std::exchange(taken_, {}); }
  void readStills(ReadAsset read) { readKept_ = std::move(read); }
  [[nodiscard]] bool waitsStill() const {
    return std::ranges::any_of(stills_, [](const auto& known) { return known.second.number == 0; });
  }
  // Tudo o que for desenhado entre os dois sai na lista de finish().
  void begin(Renderer& renderer, Extent size);
  [[nodiscard]] Overlay finish();
  // Abre uma imagem adiantada, que LoadTexture pega pronta. Qualquer thread pode chamar as duas.
  void prepare(const std::string& name);
  void forget(const std::string& name);
  // O primeiro erro desde a última vez.
  [[nodiscard]] std::optional<Error> takeError() { return std::exchange(error_, std::nullopt); }

  Rml::CompiledGeometryHandle CompileGeometry(Rml::Span<const Rml::Vertex> vertices,
                                              Rml::Span<const int> indices) override;
  void RenderGeometry(Rml::CompiledGeometryHandle geometry, Rml::Vector2f translation,
                      Rml::TextureHandle texture) override;
  void ReleaseGeometry(Rml::CompiledGeometryHandle geometry) override { meshes_.erase(geometry); }

  Rml::TextureHandle LoadTexture(Rml::Vector2i& size, const Rml::String& source) override;
  Rml::TextureHandle GenerateTexture(Rml::Span<const Rml::byte> source, Rml::Vector2i size) override;
  void ReleaseTexture(Rml::TextureHandle texture) override;

  void EnableScissorRegion(bool enable) override;
  void SetScissorRegion(Rml::Rectanglei region) override;
  void EnableClipMask(bool enable) override { masked_ = enable; }
  void RenderToClipMask(Rml::ClipMaskOperation operation, Rml::CompiledGeometryHandle geometry,
                        Rml::Vector2f translation) override;
  void SetTransform(const Rml::Matrix4f* transform) override;

  Rml::LayerHandle PushLayer() override;
  void CompositeLayers(Rml::LayerHandle source, Rml::LayerHandle destination, Rml::BlendMode mode,
                       Rml::Span<const Rml::CompiledFilterHandle> filters) override;
  void PopLayer() override;
  Rml::TextureHandle SaveLayerAsTexture() override;
  Rml::CompiledFilterHandle SaveLayerAsMaskImage() override;

  Rml::CompiledFilterHandle CompileFilter(const Rml::String& name, const Rml::Dictionary& values) override;
  void ReleaseFilter(Rml::CompiledFilterHandle filter) override;
  Rml::CompiledShaderHandle CompileShader(const Rml::String& name, const Rml::Dictionary& values) override;
  void RenderShader(Rml::CompiledShaderHandle shader, Rml::CompiledGeometryHandle geometry,
                    Rml::Vector2f translation, Rml::TextureHandle texture) override;
  void ReleaseShader(Rml::CompiledShaderHandle shader) override { gradients_.erase(shader); }

 private:
  // Uma imagem só vai para a placa quando é desenhada.
  struct Texture {
    std::vector<Image> waiting;  // ela e as versões menores
    OverlayImage image;
    std::string still;  // mostra a foto com esse nome
  };
  struct Still {
    WantedStill wanted;
    std::uint32_t number = 0;  // zero: ainda não foi tirada
  };
  void fail(Error error) {
    if (!error_) error_ = std::move(error);
  }
  [[nodiscard]] OverlayPlace place(Rml::CompiledGeometryHandle geometry, Rml::Vector2f translation);
  // Vazia, se não veio adiantada.
  std::vector<Image> takeEarly(const std::string& name);
  OverlayImage imageOf(Rml::TextureHandle texture);
  // Uma imagem nova, do tamanho dado, para guardar um pedaço da tela.
  std::uint32_t reserve(Extent extent);
  void giveBack(std::uint32_t saved) { leaving_.push_back(saved); }

  ReadAsset read_, readKept_;
  Renderer* renderer_ = nullptr;
  Extent size_;
  Overlay overlay_;
  std::optional<Error> error_;

  Shelf<std::shared_ptr<const OverlayMesh>> meshes_;
  Shelf<Texture> textures_;
  Shelf<OverlayFilter> filters_;
  Shelf<std::shared_ptr<const OverlayGradient>> gradients_;
  std::map<std::string, Still> stills_;
  std::vector<TakenStill> taken_;
  std::map<std::uint32_t, Extent> saved_;
  std::vector<std::uint32_t> leaving_;  // ainda servem ao quadro que está sendo anotado
  std::vector<OverlayImage> dropped_;

  std::array<std::array<float, 4>, 4> turn_ = OverlayPlace{}.turn;
  std::optional<OverlayBox> inside_;
  OverlayBox region_;
  bool masked_ = false;
  std::mutex ahead_;                                 // guarda as duas de baixo
  std::map<std::string, std::vector<Image>> early_;  // as adiantadas que ninguém pediu ainda
  std::size_t earlyBytes_ = 0;
  std::uint32_t depth_ = 0;
};

}  // namespace adam
