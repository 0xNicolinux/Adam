#include "interface/painter.hpp"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/RenderInterface.h>
#include <RmlUi/Core/Span.h>
#include <RmlUi/Core/Types.h>
#include <RmlUi/Core/Vertex.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/error.hpp"
#include "base/image.hpp"
#include "base/png.hpp"
#include "render/overlay.hpp"
#include "render/renderer.hpp"

namespace adam {
namespace {

// Quanto guardar de imagens adiantadas, em bytes: umas cinquenta ilustrações de meia tela.
constexpr std::size_t mostEarly = std::size_t{128} << 20U;
constexpr std::string_view stillPrefix = "still:";
constexpr std::string_view keptPrefix = "kept:";

std::size_t bytesOf(const std::vector<Image>& levels) {
  std::size_t sum = 0;
  for (const Image& level : levels) sum += level.rgba.size();
  return sum;
}

constexpr std::uint32_t stillHeight = 720;  // uma foto maior é reduzida pela metade até caber

}  // namespace

void Painter::wantStills(const std::map<std::string, WantedStill>& wanted) {
  std::erase_if(stills_, [&](const auto& known) {
    const auto still = wanted.find(known.first);
    if (still != wanted.end() && still->second.id == known.second.wanted.id) return false;
    if (known.second.number != 0) giveBack(known.second.number);
    return true;
  });
  for (const auto& [name, one] : wanted) stills_.try_emplace(name, Still{.wanted = one});
}

void Painter::begin(Renderer& renderer, Extent size) {
  renderer_ = &renderer;
  size_ = size;
  overlay_ = {};
  turn_ = OverlayPlace{}.turn;
  inside_.reset();
  region_ = {.right = static_cast<std::int32_t>(size.width),
             .bottom = static_cast<std::int32_t>(size.height)};
  masked_ = false;
  depth_ = 0;
  for (const std::uint32_t number : std::exchange(leaving_, {})) saved_.erase(number);
  for (const OverlayImage image : std::exchange(dropped_, {})) renderer.drop(image);
  for (auto& [name, still] : stills_) {
    if (still.number != 0) continue;
    Extent extent = size;
    while (extent.height > stillHeight) extent = {.width = extent.width / 2, .height = extent.height / 2};
    still.number = reserve(extent);
    OverlaySave order{.number = still.number, .from = {}, .whole = true};
    if (still.wanted.kept) {
      order.taken = [this, own = name](Image image) {
        taken_.push_back({.name = own, .image = std::move(image)});
      };
    }
    overlay_.orders.emplace_back(std::move(order));
  }
}

Overlay Painter::finish() {
  for (const auto& [number, extent] : saved_) overlay_.saved.push_back({.number = number, .extent = extent});
  renderer_ = nullptr;
  return std::exchange(overlay_, {});
}

OverlayPlace Painter::place(Rml::CompiledGeometryHandle geometry, Rml::Vector2f translation) {
  return {.mesh = meshes_.at(geometry),
          .shift = {translation.x, translation.y},
          .turn = turn_,
          .inside = inside_};
}

Rml::CompiledGeometryHandle Painter::CompileGeometry(Rml::Span<const Rml::Vertex> vertices,
                                                     Rml::Span<const int> indices) {
  auto mesh = std::make_shared<OverlayMesh>();
  mesh->vertices.reserve(vertices.size());
  for (const Rml::Vertex& v : vertices) {
    mesh->vertices.push_back({.at = {v.position.x, v.position.y},
                              .color = {v.colour.red, v.colour.green, v.colour.blue, v.colour.alpha},
                              .uv = {v.tex_coord.x, v.tex_coord.y}});
  }
  mesh->indices.reserve(indices.size());
  for (const int index : indices) mesh->indices.push_back(static_cast<std::uint32_t>(index));
  return meshes_.add(std::move(mesh));
}

void Painter::RenderGeometry(Rml::CompiledGeometryHandle geometry, Rml::Vector2f translation,
                             Rml::TextureHandle texture) {
  if (texture != 0) {
    const std::string& still = textures_.at(texture).still;
    if (!still.empty() && !stills_.contains(still)) return;
  }
  overlay_.orders.emplace_back(
      OverlayDraw{.place = place(geometry, translation), .image = imageOf(texture), .masked = masked_});
}

OverlayImage Painter::imageOf(Rml::TextureHandle texture) {
  if (texture == 0) return {};
  Texture& found = textures_.at(texture);
  if (!found.still.empty()) return {.number = stills_.at(found.still).number, .saved = true};
  if (found.image.number == 0 && renderer_ != nullptr) {
    const auto kept = renderer_->keep(found.waiting);
    if (!kept) {
      fail(kept.error());
      return {};
    }
    found.image = *kept;
    found.waiting = {};
  }
  return found.image;
}

// Um erro aqui não para nada: ele volta quando uma tela pedir a imagem.
void Painter::prepare(const std::string& name) {
  const auto file = read_(name);
  if (!file) return;
  auto image = readPng(std::as_bytes(std::span(*file)));
  if (!image) return;
  std::vector<Image> levels = overlayLevels(*std::move(image));
  const std::scoped_lock lock(ahead_);
  const std::size_t bytes = bytesOf(levels);
  if (earlyBytes_ + bytes > mostEarly || !early_.try_emplace(name, std::move(levels)).second) return;
  earlyBytes_ += bytes;
}

void Painter::forget(const std::string& name) { (void)takeEarly(name); }

std::vector<Image> Painter::takeEarly(const std::string& name) {
  const std::scoped_lock lock(ahead_);
  auto found = early_.extract(name);
  if (!found) return {};
  earlyBytes_ -= bytesOf(found.mapped());
  return std::move(found.mapped());
}

Rml::TextureHandle Painter::LoadTexture(Rml::Vector2i& size, const Rml::String& source) {
  if (source.starts_with(stillPrefix)) {
    size = {1280, 720};  // a tela diz o tamanho; isto só vale se ela não disser
    return textures_.add({.still = source.substr(stillPrefix.size())});
  }
  if (std::vector<Image> ready = takeEarly(source); !ready.empty()) {
    const Extent extent = ready.front().extent;
    size = {static_cast<int>(extent.width), static_cast<int>(extent.height)};
    return textures_.add({.waiting = std::move(ready)});
  }
  const bool kept = source.starts_with(keptPrefix);
  const auto file = !kept       ? read_(source)
                    : readKept_ ? readKept_(source.substr(keptPrefix.size()))
                                : std::unexpected(Error{"não há onde guardar fotos", source});
  if (!file && kept) {  // ainda não foi tirada: o nome inteiro não é o de nenhuma, e nada aparece
    size = {1280, 720};
    return textures_.add({.still = source});
  }
  if (!file) {
    fail(file.error());
    return 0;
  }
  auto image = readPng(std::as_bytes(std::span(*file)));
  if (!image) {
    fail({image.error().message, source});
    return 0;
  }
  size = {static_cast<int>(image->extent.width), static_cast<int>(image->extent.height)};
  return textures_.add({.waiting = overlayLevels(*std::move(image))});
}

Rml::TextureHandle Painter::GenerateTexture(Rml::Span<const Rml::byte> source, Rml::Vector2i size) {
  Image image{
      .extent = {.width = static_cast<std::uint32_t>(size.x), .height = static_cast<std::uint32_t>(size.y)},
      .rgba = {source.begin(), source.end()}};
  return textures_.add({.waiting = {std::move(image)}});
}

void Painter::ReleaseTexture(Rml::TextureHandle texture) {
  const OverlayImage image = textures_.at(texture).image;
  textures_.erase(texture);
  if (image.saved) {
    giveBack(image.number);
  } else if (image.number != 0) {
    dropped_.push_back(image);
  }
}

void Painter::EnableScissorRegion(bool enable) { inside_ = enable ? std::optional(region_) : std::nullopt; }

void Painter::SetScissorRegion(Rml::Rectanglei region) {
  region_ = {.left = region.Left(), .top = region.Top(), .right = region.Right(), .bottom = region.Bottom()};
  inside_ = region_;
}

void Painter::RenderToClipMask(Rml::ClipMaskOperation operation, Rml::CompiledGeometryHandle geometry,
                               Rml::Vector2f translation) {
  using Kind = OverlayMask::Kind;
  const Kind kind = operation == Rml::ClipMaskOperation::Set          ? Kind::inside
                    : operation == Rml::ClipMaskOperation::SetInverse ? Kind::outside
                                                                      : Kind::both;
  overlay_.orders.emplace_back(OverlayMask{.place = place(geometry, translation), .kind = kind});
}

void Painter::SetTransform(const Rml::Matrix4f* transform) {
  turn_ = OverlayPlace{}.turn;
  if (transform == nullptr) return;
  for (std::size_t row = 0; row < 4; ++row) {
    const Rml::Matrix4f& from = *transform;
    const auto values = from.GetRow(static_cast<int>(row));
    for (std::size_t column = 0; column < 4; ++column) {
      turn_.at(row).at(column) = values[static_cast<int>(column)];
    }
  }
}

Rml::LayerHandle Painter::PushLayer() {
  overlay_.orders.emplace_back(OverlayPush{});
  return ++depth_;
}

void Painter::PopLayer() {
  overlay_.orders.emplace_back(OverlayPop{});
  --depth_;
}

void Painter::CompositeLayers(Rml::LayerHandle source, Rml::LayerHandle destination, Rml::BlendMode mode,
                              Rml::Span<const Rml::CompiledFilterHandle> filters) {
  OverlayCompose order{.from = static_cast<std::uint32_t>(source),
                       .to = static_cast<std::uint32_t>(destination),
                       .replace = mode == Rml::BlendMode::Replace,
                       .masked = masked_,
                       .filters = {},
                       .inside = inside_};
  for (const Rml::CompiledFilterHandle filter : filters) order.filters.push_back(filters_.at(filter));
  overlay_.orders.emplace_back(std::move(order));
}

std::uint32_t Painter::reserve(Extent extent) {
  std::uint32_t number = 1;
  while (saved_.contains(number)) ++number;
  saved_[number] = extent;
  return number;
}

Rml::TextureHandle Painter::SaveLayerAsTexture() {
  const OverlayBox from = inside_.value_or(region_);
  const std::uint32_t number =
      reserve({.width = static_cast<std::uint32_t>(std::max(from.right - from.left, 1)),
               .height = static_cast<std::uint32_t>(std::max(from.bottom - from.top, 1))});
  overlay_.orders.emplace_back(OverlaySave{.number = number, .from = from});
  return textures_.add({.image = {.number = number, .saved = true}});
}

Rml::CompiledFilterHandle Painter::SaveLayerAsMaskImage() {
  const std::uint32_t number = reserve(size_);
  overlay_.orders.emplace_back(OverlaySave{.number = number, .from = {}});
  return filters_.add({.kind = OverlayFilter::Kind::mask, .saved = number});
}

void Painter::ReleaseFilter(Rml::CompiledFilterHandle filter) {
  if (const std::uint32_t saved = filters_.at(filter).saved; saved != 0) giveBack(saved);
  filters_.erase(filter);
}

void Painter::RenderShader(Rml::CompiledShaderHandle shader, Rml::CompiledGeometryHandle geometry,
                           Rml::Vector2f translation, Rml::TextureHandle /*texture*/) {
  overlay_.orders.emplace_back(OverlayDraw{
      .place = place(geometry, translation), .gradient = gradients_.at(shader), .masked = masked_});
}

}  // namespace adam
