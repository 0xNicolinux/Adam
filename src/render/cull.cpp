#include "render/cull.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "estado/schema.hpp"
#include "render/frame_data.hpp"
#include "render/matrix.hpp"

namespace adam {

Sight::Sight(const Matrix& clip) {
  const auto plane = [&](float whole, std::size_t axis, float side) {
    Row out{};
    for (std::size_t i = 0; i < 4; ++i) out[i] = (clip[3][i] * whole) + (clip[axis][i] * side);
    // Com o comprimento 1, a conta dá metros. O plano do infinito não tem direção: fica como está.
    const float size = length({out[0], out[1], out[2]});
    for (float& value : out) value /= size > 0 ? size : 1;
    return out;
  };
  // Os dois últimos são o plano mais perto, em que a profundidade é 1, e o mais longe, em que é 0.
  planes_ = {plane(1, 0, 1),  plane(1, 0, -1), plane(1, 1, 1),
             plane(1, 1, -1), plane(1, 2, -1), plane(0, 2, 1)};
}

bool Sight::sees(const Ball& ball) const {
  return std::ranges::all_of(
      planes_, [&](const Row& p) { return dot({p[0], p[1], p[2]}, ball.at) + p[3] >= -ball.radius; });
}

std::uint32_t levelFor(const Batch& batch, const Ball& ball, const Slack& slack) {
  // bend() pode dobrar onde a versão leve não tem vértices.
  if (batch.levels.size() == 1 || (batch.game != nullptr && batch.game->bends)) return 0;
  const float allowed = slack.base + (slack.each * std::max(length(ball.at - slack.eye) - ball.radius, 0.0F));
  std::uint32_t level = 0;
  while (level + 1 < batch.levels.size() && batch.levels[level + 1].error * ball.radius <= allowed) ++level;
  return level;
}

std::vector<Drawing> pick(FrameInput& input, const Sight& sight, const std::optional<Ball>& within,
                          bool shades, const Slack& slack, float smallest) {
  std::vector<Drawing> out;
  std::vector<std::vector<std::uint32_t>> found;  // por versão da malha, e os inteiros à parte
  for (std::uint32_t b = 0; b < input.batches.size(); ++b) {
    const Batch& batch = input.batches[b];
    if (batch.veiled && !shades) continue;
    found.resize(std::max(found.size(), batch.levels.size() * 2));
    // A sombra do que é inteiro não precisa da imagem dele.
    const bool whole = shades && (batch.game == nullptr || !batch.game->cuts);
    for (std::uint32_t i = batch.first; i < batch.first + batch.count; ++i) {
      if (shades && (input.instances[i].kind & shadeless) != 0) continue;
      const Ball& ball = input.balls[i];
      if (ball.radius < smallest) continue;
      if (within) {
        const float away = length(ball.at - within->at);
        if (away > ball.radius + within->radius) continue;
        if (input.instances[i].glow > 0 && ball.radius < within->radius * 0.2F && away < ball.radius * 3)
          continue;
      }
      if (!sight.sees(ball)) continue;
      const std::size_t solid = whole && isSolid(input.instances[i]) ? 1 : 0;
      found[(std::size_t{levelFor(batch, ball, slack)} * 2) + solid].push_back(i);
    }
    for (std::uint32_t one = 0; one < batch.levels.size() * 2; ++one) {
      std::vector<std::uint32_t>& these = found[one];
      if (these.empty()) continue;
      out.push_back({.batch = b,
                     .first = static_cast<std::uint32_t>(input.order.size()),
                     .count = static_cast<std::uint32_t>(these.size()),
                     .level = one / 2,
                     .solid = one % 2 == 1});
      input.order.insert(input.order.end(), these.begin(), these.end());
      these.clear();
    }
  }
  return out;
}

}  // namespace adam
