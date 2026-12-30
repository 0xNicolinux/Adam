#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "base/image.hpp"
#include "gpu/commands.hpp"
#include "gpu/graph.hpp"
#include "gpu/types.hpp"
#include "render/passes/passes.hpp"

namespace adam {
namespace {

// Igual a Push em shaders/bloom.slang.
struct Push {
  std::uint32_t source = 0, below = 0;
  float part = 0;
};

void add(Graph& graph, std::string name, PipelineId pipeline, GraphTexture out, GraphTexture source,
         std::optional<GraphTexture> below, float part) {
  std::vector<GraphTexture> reads = {source};
  if (below) reads.push_back(*below);
  graph.pass({.name = std::move(name),
              .colors = {{.texture = out, .clear = {}}},
              .reads = std::move(reads),
              .draw = [=](Commands& commands) {
                const Push push{.source = commands.texture(source).index,
                                .below = below ? commands.texture(*below).index : 0,
                                .part = part};
                commands.use(pipeline);
                commands.push(std::as_bytes(std::span(&push, 1)));
                commands.draw(3);
              }});
}

}  // namespace

GraphTexture addBloom(Graph& graph, const BloomPipelines& pipelines, Extent size, GraphTexture light,
                      const std::optional<MeanHistory>& mean) {
  constexpr std::size_t most = 7;
  constexpr std::uint32_t least = 8;
  std::vector<GraphTexture> stack;
  std::vector<Extent> sizes;
  Extent now = size;
  // A menor tem uns 8 pontos de lado: o brilho alcança a mesma parte da tela em qualquer tamanho dela.
  while (stack.empty() || (stack.size() < most && std::min(now.width, now.height) >= least * 2)) {
    now = {.width = std::max(now.width / 2, 1U), .height = std::max(now.height / 2, 1U)};
    const GraphTexture next = graph.texture(std::format("brilho {}", stack.size()), now, Format::hdr);
    add(graph, "brilho, descida", pipelines.down, next, stack.empty() ? light : stack.back(), {},
        stack.empty() ? 1 : 0);
    stack.push_back(next);
    sizes.push_back(now);
  }
  if (mean) add(graph, "claridade média", pipelines.mean, mean->kept, stack.back(), mean->past, mean->part);
  GraphTexture sum = stack.back();
  for (std::size_t i = stack.size() - 1; i-- > 0;) {
    const GraphTexture next = graph.texture(std::format("brilho somado {}", i), sizes[i], Format::hdr);
    add(graph, "brilho, subida", pipelines.up, next, stack[i], sum, 0);
    sum = next;
  }
  return sum;
}

}  // namespace adam
