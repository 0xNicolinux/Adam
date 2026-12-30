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
  // O shader do jogo pode dobrar onde a versão leve não tem vértices.
  if (batch.levels.size() == 1 || batch.game != nullptr) return 0;
  const float allowed = slack.base + (slack.each * std::max(length(ball.at - slack.eye) - ball.radius, 0.0F));
  std::uint32_t level = 0;
  while (level + 1 < batch.levels.size() && batch.levels[level + 1].error * ball.radius <= allowed) ++level;
  return level;
}

std::vector<Drawing> pick(FrameInput& input, const Sight& sight, const std::optional<Ball>& within,
                          bool veiled, const Slack& slack) {
  std::vector<Drawing> out;
  std::vector<std::vector<std::uint32_t>> found;  // por versão da malha
  for (std::uint32_t b = 0; b < input.batches.size(); ++b) {
    const Batch& batch = input.batches[b];
    if (batch.veiled && !veiled) continue;
    found.resize(std::max(found.size(), batch.levels.size()));
    for (std::uint32_t i = batch.first; i < batch.first + batch.count; ++i) {
      const Ball& ball = input.balls[i];
      if (within) {
        const float away = length(ball.at - within->at);
        if (away > ball.radius + within->radius) continue;
        if (input.instances[i].glow > 0 && ball.radius < within->radius * 0.2F && away < ball.radius * 3)
          continue;
      }
      if (sight.sees(ball)) found[levelFor(batch, ball, slack)].push_back(i);
    }
    for (std::uint32_t level = 0; level < batch.levels.size(); ++level) {
      std::vector<std::uint32_t>& these = found[level];
      if (these.empty()) continue;
      out.push_back({.batch = b,
                     .first = static_cast<std::uint32_t>(input.order.size()),
                     .count = static_cast<std::uint32_t>(these.size()),
                     .level = level});
      input.order.insert(input.order.end(), these.begin(), these.end());
      these.clear();
    }
  }
  return out;
}

}  // namespace adam
