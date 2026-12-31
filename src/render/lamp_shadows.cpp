#include "render/lamp_shadows.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include <vector>

#include "base/hash.hpp"
#include "render/frame_data.hpp"
#include "render/levels.hpp"

namespace adam {
namespace {

// O que aparece em uma face, resumido.
struct Seen {
  std::uint64_t signature = 0;
  bool sways = false;  // o shader do jogo muda a forma ou os furos com a hora
};

class Digest {
 public:
  template <class T>
  void add(const T& value) {
    const std::uint64_t one = hashLong(std::as_bytes(std::span(&value, 1)));
    const std::array<std::uint64_t, 2> both{sum_, one};
    sum_ = hashLong(std::as_bytes(std::span(both)));
  }
  [[nodiscard]] std::uint64_t sum() const { return sum_; }

 private:
  std::uint64_t sum_ = 0;
};

// Vazio: algo ali muda a cada quadro.
std::optional<Seen> seenIn(const FrameInput& input, const ShadowView& view) {
  if (!view.sparks.empty()) return std::nullopt;
  Seen out;
  Digest digest;
  // No planeta redondo, a lâmpada baixa junto com o que está em volta dela enquanto a câmera anda: conta a
  // altura de antes da curva, em centímetros.
  const float x = view.from.x - input.frame.eye[0], z = view.from.z - input.frame.eye[2];
  const float height = view.from.y + (((x * x) + (z * z)) * input.frame.bend / 2);
  digest.add(std::array{view.from.x, std::round(height * 100), view.from.z});
  digest.add(std::array{view.tile.x, view.tile.y, view.tile.width, view.tile.height});
  for (const Drawing& drawing : view.drawings) {
    const Batch& batch = input.batches.at(drawing.batch);
    if (batch.holds) return std::nullopt;
    const bool plays = batch.game != nullptr && (batch.game->bends || batch.game->cuts);
    out.sways = out.sways || plays;
    const Level& level = batch.levels[drawing.level];
    digest.add(
        std::array{batch.vertices.index, batch.indices.index, level.first, level.count, drawing.count});
    digest.add(batch.game);
    for (std::uint32_t i = drawing.first; i < drawing.first + drawing.count; ++i) {
      const InstanceData& one = input.instances.at(input.order.at(i));
      digest.add(one.rows);
      digest.add(std::array{one.image, one.kind, one.extra});
      digest.add(one.opacity);
      if (!plays) continue;
      digest.add(one.dials);
      digest.add(one.dialTint);
    }
  }
  out.signature = digest.sum();
  return out;
}

}  // namespace

void LampShadows::keep(FrameInput& input, std::size_t firstView, std::uint64_t drawn, bool quick) {
  const auto views = std::span(input.views).subspan(std::min(firstView, input.views.size()));
  // O que balança ao vento não precisa de sombra nova em todo quadro. Cada face espera na sua vez.
  const std::uint64_t wait = quick ? 4 : 2;
  std::vector<std::optional<Seen>> seen;
  seen.reserve(views.size());
  for (ShadowView& view : views) {
    const auto& now = seen.emplace_back(seenIn(input, view));
    const auto& known = faces_.at(view.place);
    if (!now || !known || known->signature != now->signature) continue;
    // O que muda é a inclinação do chão em volta. Até meio ponto da sombra, ninguém vê.
    const float gone = std::hypot(input.frame.eye[0] - known->eyeX, input.frame.eye[2] - known->eyeZ);
    if (gone * input.frame.bend > view.data.texel[0] / 2) continue;
    if (now->sways && (drawn + view.place) % wait == 0) continue;
    view.kept = true;
  }
  // Sem nenhuma guardada, a passada limpa o atlas inteiro.
  if (std::ranges::none_of(views, &ShadowView::kept)) forget();
  for (std::size_t i = 0; i < views.size(); ++i) {
    const ShadowView& view = views[i];
    if (view.kept) continue;
    auto& face = faces_.at(view.place);
    face.reset();
    if (const auto& now = seen[i])
      face = Face{.signature = now->signature, .eyeX = input.frame.eye[0], .eyeZ = input.frame.eye[2]};
  }
}

}  // namespace adam
