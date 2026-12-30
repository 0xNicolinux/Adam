#include "render/overlay.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <map>
#include <optional>
#include <span>
#include <utility>
#include <variant>
#include <vector>

#include "base/image.hpp"
#include "gpu/commands.hpp"
#include "gpu/graph.hpp"
#include "gpu/types.hpp"
#include "render/passes/passes.hpp"

namespace adam {
namespace {

// Igual a Push em shaders/overlay.slang.
struct DrawPush {
  std::uint64_t corners = 0, indices = 0, gradient = 0;
  std::array<std::array<float, 4>, 4> turn{};
  std::array<float, 2> shift{}, size{};
  std::uint32_t image = 0, mask = 0;
};

constexpr std::uint32_t isGradient = 0xffffffff;

// Igual a Push em shaders/filters.slang.
enum class FilterKind : std::uint32_t { copy, colors, blur, shadow, mask };
struct FilterPush {
  std::array<std::array<float, 4>, 4> rows{};
  std::array<float, 2> shift{}, along{};
  float spread = 0;
  FilterKind kind = FilterKind::copy;
  std::uint32_t source = 0, other = 0;
  std::array<float, 2> size{};
};

template <class T>
std::span<const std::byte> bytesOf(const T& value) {
  return std::as_bytes(std::span(&value, 1));
}

std::array<float, 2> sizeOf(Extent extent) {
  return {static_cast<float>(extent.width), static_cast<float>(extent.height)};
}

Rect inside(const std::optional<OverlayBox>& box, Extent size) {
  if (!box) return {.width = size.width, .height = size.height};
  const auto width = static_cast<std::int32_t>(size.width);
  const auto height = static_cast<std::int32_t>(size.height);
  const std::int32_t left = std::clamp(box->left, 0, width);
  const std::int32_t top = std::clamp(box->top, 0, height);
  return {.x = static_cast<std::uint32_t>(left),
          .y = static_cast<std::uint32_t>(top),
          .width = static_cast<std::uint32_t>(std::clamp(box->right, left, width) - left),
          .height = static_cast<std::uint32_t>(std::clamp(box->bottom, top, height) - top)};
}

// Transforma as ordens em passadas. Desenhos seguidos na mesma camada vão em uma só.
class Writer {
 public:
  Writer(Graph& graph, const OverlayPipelines& pipelines, Extent size, const Overlay& overlay)
      : graph_(graph), pipelines_(pipelines), size_(size) {
    for (const Overlay::Saved& saved : overlay.saved) {
      saved_[saved.number] = {.texture = graph.kept(std::format("interface guardada {}", saved.number),
                                                    saved.extent, Format::color),
                              .extent = saved.extent};
    }
  }

  GraphTexture write(GraphTexture scene, const Overlay& overlay) {
    push();
    layers_[0].clear.reset();
    addFull(0, {.kind = FilterKind::copy, .size = sizeOf(size_)}, scene, {}, false, {});
    for (const Overlay::Order& order : overlay.orders) {
      std::visit([this](const auto& one) { add(one); }, order);
    }
    return averageOf(0);
  }

 private:
  struct Layer {
    GraphTexture fine;
    std::optional<std::array<float, 4>> clear;
  };
  struct Kept {
    GraphTexture texture;
    Extent extent;
  };

  void push() {
    flush();
    if (fines_.size() == depth_) {
      fines_.push_back(graph_.fine(std::format("interface {}", depth_), size_, Format::color));
    }
    layers_.push_back({.fine = fines_[depth_], .clear = std::array<float, 4>{}});
    ++depth_;
  }

  void add(const OverlayPush& /*order*/) { push(); }
  void add(const OverlayPop& /*order*/) {
    flush();
    if (layers_.size() == 1) return;
    layers_.pop_back();
    --depth_;
  }
  void add(const OverlayDraw& order) { waiting_.push_back(order); }

  Target targetOf(Layer& layer) const {
    return {.texture = layer.fine, .clear = std::exchange(layer.clear, std::nullopt)};
  }

  // Desenha o que está esperando na camada de cima.
  void flush() {
    if (waiting_.empty()) return;
    std::vector<GraphTexture> reads;
    for (const OverlayDraw& draw : waiting_) {
      if (draw.masked && mask_) reads.push_back(*mask_);
      if (draw.image.saved) reads.push_back(saved_.at(draw.image.number).texture);
    }
    graph_.pass({.name = "interface",
                 .colors = {targetOf(layers_.back())},
                 .reads = std::move(reads),
                 .draw = [draws = std::exchange(waiting_, {}), pipeline = pipelines_.draw, mask = mask_,
                          saved = saved_, size = size_](Commands& commands) {
                   commands.use(pipeline);
                   for (const OverlayDraw& draw : draws) {
                     DrawPush push;
                     push.image = draw.image.saved
                                      ? commands.texture(saved.at(draw.image.number).texture).index
                                      : draw.image.number;
                     if (draw.gradient) {
                       push.gradient = commands.upload(bytesOf(*draw.gradient));
                       push.image = isGradient;
                     }
                     push.mask = draw.masked && mask ? commands.texture(*mask).index : 0;
                     drawMesh(commands, draw.place, push, size);
                   }
                 }});
  }

  static void drawMesh(Commands& commands, const OverlayPlace& place, DrawPush push, Extent size) {
    const Rect area = inside(place.inside, size);
    if (area.width == 0 || area.height == 0) return;
    push.corners = commands.upload(std::as_bytes(std::span(place.mesh->vertices)));
    push.indices = commands.upload(std::as_bytes(std::span(place.mesh->indices)));
    push.turn = place.turn;
    push.shift = place.shift;
    push.size = sizeOf(size);
    commands.clip(area);
    commands.push(bytesOf(push));
    commands.draw(static_cast<std::uint32_t>(place.mesh->indices.size()));
  }

  void add(const OverlayMask& order) {
    flush();
    if (!fineMask_) {
      fineMask_ = graph_.fine("recorte fino", size_, Format::pair);
      for (int i = 0; i < 2; ++i)
        masks_.push_back(graph_.texture(std::format("recorte {}", i), size_, Format::pair));
    }
    const std::optional<GraphTexture> past = order.kind == OverlayMask::Kind::both ? mask_ : std::nullopt;
    turn_ = 1 - turn_;
    mask_ = masks_[turn_];
    const bool opens = order.kind != OverlayMask::Kind::outside;
    const float rest = opens ? 0 : 1;
    std::vector<GraphTexture> reads;
    if (past) reads.push_back(*past);
    graph_.pass(
        {.name = "recorte",
         .colors = {{.texture = *fineMask_, .clear = std::array{rest, rest, rest, rest}, .average = mask_}},
         .reads = std::move(reads),
         .draw = [place = order.place, past, opens, pipeline = pipelines_.mask,
                  size = size_](Commands& commands) {
           commands.use(pipeline);
           drawMesh(commands, place,
                    {.image = opens ? 1U : 0U, .mask = past ? commands.texture(*past).index : 0}, size);
         }});
  }

  // A camada pronta para ser lida.
  GraphTexture averageOf(std::uint32_t number) {
    flush();
    while (averages_.size() <= number) {
      averages_.push_back(
          graph_.texture(std::format("interface {} pronta", averages_.size()), size_, Format::color));
    }
    Target target = targetOf(layers_.at(number));
    target.average = averages_[number];
    graph_.pass({.name = "interface pronta", .colors = {target}, .draw = [](Commands&) {}});
    return averages_[number];
  }

  // Cobre a camada, ou um pedaço dela, com uma imagem.
  void addFull(std::uint32_t to, FilterPush push, GraphTexture source, const std::optional<OverlayBox>& box,
               bool masked, const std::optional<bool>& replace) {
    std::vector<GraphTexture> reads = {source};
    const std::optional<GraphTexture> mask = masked ? mask_ : std::nullopt;
    if (mask) reads.push_back(*mask);
    graph_.pass({.name = "interface: camada",
                 .colors = {targetOf(layers_.at(to))},
                 .reads = std::move(reads),
                 .draw = [push, source, mask, area = inside(box, size_),
                          pipeline = replace.value_or(false) ? pipelines_.replace : pipelines_.compose](
                             Commands& commands) mutable {
                   if (area.width == 0 || area.height == 0) return;
                   push.source = commands.texture(source).index;
                   push.other = mask ? commands.texture(*mask).index : 0;
                   commands.use(pipeline);
                   commands.clip(area);
                   commands.push(bytesOf(push));
                   commands.draw(3);
                 }});
  }

  // Lê source, faz a conta e escreve em uma imagem com esse nome e tamanho.
  GraphTexture filter(const std::string& name, Extent extent, FilterPush push, GraphTexture source,
                      std::optional<GraphTexture> other = {}) {
    const auto known = work_.find({name, extent.width});
    const GraphTexture out =
        known != work_.end() ? known->second : graph_.texture(name, extent, Format::color);
    work_[{name, extent.width}] = out;
    std::vector<GraphTexture> reads = {source};
    if (other) reads.push_back(*other);
    graph_.pass(
        {.name = "interface: filtro",
         .colors = {{.texture = out, .clear = std::array<float, 4>{}}},
         .reads = std::move(reads),
         .draw = [push, source, other, extent, pipeline = pipelines_.filter](Commands& commands) mutable {
           push.source = commands.texture(source).index;
           push.other = other ? commands.texture(*other).index : 0;
           push.size = sizeOf(extent);
           commands.use(pipeline);
           commands.push(bytesOf(push));
           commands.draw(3);
         }});
    return out;
  }

  // Um borrão largo é feito em uma imagem menor: custa o mesmo que um estreito.
  GraphTexture blurred(GraphTexture source, float spread) {
    if (spread < 0.3F) return source;
    Extent extent = size_;
    int level = 0;
    while (spread > 4 && std::min(extent.width, extent.height) > 16) {
      extent = {.width = (extent.width + 1) / 2, .height = (extent.height + 1) / 2};
      source = filter(std::format("borrão {}", ++level), extent, {}, source);
      spread /= 2;
    }
    const GraphTexture half = filter(std::format("borrão {} deitado", level), extent,
                                     {.along = {1, 0}, .spread = spread, .kind = FilterKind::blur}, source);
    const GraphTexture both = filter(std::format("borrão {} em pé", level), extent,
                                     {.along = {0, 1}, .spread = spread, .kind = FilterKind::blur}, half);
    return level == 0 ? both : filter(next(), size_, {}, both);
  }

  // Duas imagens se revezam entre os filtros, para nenhuma ser lida e escrita na mesma passada.
  std::string next() {
    flip_ = !flip_;
    return flip_ ? "filtro par" : "filtro ímpar";
  }

  GraphTexture apply(const OverlayFilter& one, GraphTexture source) {
    switch (one.kind) {
      case OverlayFilter::Kind::blur:
        return blurred(source, one.blur);
      case OverlayFilter::Kind::colors:
        return filter(next(), size_, {.rows = one.matrix, .kind = FilterKind::colors}, source);
      case OverlayFilter::Kind::mask:
        return filter(next(), size_, {.kind = FilterKind::mask}, source, saved_.at(one.saved).texture);
      case OverlayFilter::Kind::shadow:
        break;
    }
    // A sombra fica por baixo do que a faz.
    const GraphTexture cast = filter(
        "sombra", size_,
        {.rows = {one.color}, .shift = {-one.shift[0], -one.shift[1]}, .kind = FilterKind::shadow}, source);
    const GraphTexture soft = blurred(cast, one.blur);
    push();
    const auto top = static_cast<std::uint32_t>(layers_.size() - 1);
    const FilterPush copy{.size = sizeOf(size_)};
    addFull(top, copy, soft, {}, false, {});
    addFull(top, copy, source, {}, false, {});
    const GraphTexture out = averageOf(top);
    add(OverlayPop{});
    return out;
  }

  void add(const OverlayCompose& order) {
    GraphTexture source = averageOf(order.from);
    for (const OverlayFilter& one : order.filters) source = apply(one, source);
    addFull(order.to, {.size = sizeOf(size_)}, source, order.inside, order.masked, order.replace);
  }

  void add(const OverlaySave& order) {
    GraphTexture source = averageOf(static_cast<std::uint32_t>(layers_.size() - 1));
    const Kept& to = saved_.at(order.number);
    FilterPush push{.shift = {static_cast<float>(order.from.left), static_cast<float>(order.from.top)},
                    .size = sizeOf(size_)};
    if (order.whole) {
      // De metade em metade, para nenhum ponto da cena ficar de fora da conta.
      Extent extent = size_;
      for (int level = 1; extent.height > to.extent.height * 2; ++level) {
        extent = {.width = (extent.width + 1) / 2, .height = (extent.height + 1) / 2};
        source = filter(std::format("foto {}", level), extent, {}, source);
      }
      push = {.size = sizeOf(to.extent)};
    }
    graph_.pass({.name = "interface: guardar",
                 .colors = {{.texture = to.texture, .clear = std::array<float, 4>{}}},
                 .reads = {source},
                 .draw = [push, source, pipeline = pipelines_.filter](Commands& commands) mutable {
                   push.source = commands.texture(source).index;
                   commands.use(pipeline);
                   commands.push(bytesOf(push));
                   commands.draw(3);
                 }});
    if (order.taken) graph_.fetch({.texture = to.texture, .give = order.taken});
  }

  Graph& graph_;
  const OverlayPipelines& pipelines_;
  Extent size_;
  std::map<std::uint32_t, Kept> saved_;
  std::vector<Layer> layers_;
  std::vector<GraphTexture> fines_, averages_, masks_;
  std::size_t depth_ = 0;
  std::vector<OverlayDraw> waiting_;
  std::optional<GraphTexture> fineMask_, mask_;
  std::size_t turn_ = 0;
  std::map<std::pair<std::string, std::uint32_t>, GraphTexture> work_;
  bool flip_ = false;
};

}  // namespace

GraphTexture addOverlay(Graph& graph, const OverlayPipelines& pipelines, Extent size, GraphTexture scene,
                        const Overlay& overlay) {
  return Writer(graph, pipelines, size, overlay).write(scene, overlay);
}

}  // namespace adam
