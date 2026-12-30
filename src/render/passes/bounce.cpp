#include "render/bounce.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "base/image.hpp"
#include "gpu/commands.hpp"
#include "gpu/graph.hpp"
#include "gpu/types.hpp"
#include "render/frame_data.hpp"
#include "render/levels.hpp"
#include "render/passes/passes.hpp"

namespace adam {
namespace {

// Igual a BlockPush em shaders/bounce.slang.
struct BlockPush {
  std::uint64_t frame, instances, vertices, order, bones, holds, indices, blocks;
  std::uint32_t level;
};

void drawBlocks(Commands& commands, const FrameInput& input, PipelineId common, std::uint32_t level,
                std::uint64_t blocks) {
  const std::uint64_t frame = uploadFrame(commands, input, {});
  const ObjectData objects = uploadObjects(commands, input);
  for (const Drawing& drawing : input.blocks.at(level)) {
    const Batch& batch = input.batches.at(drawing.batch);
    commands.use(batch.game != nullptr ? batch.game->blocks : common);
    const Level& version = batch.levels[drawing.level];
    const BlockPush push{.frame = frame,
                         .instances = objects.instances,
                         .vertices = commands.address(batch.vertices),
                         .order = objects.order + (drawing.first * sizeof(std::uint32_t)),
                         .bones = objects.bones,
                         .holds = batch.holds ? commands.address(*batch.holds) : 0,
                         .indices = commands.address(batch.indices) + (version.first * sizeof(std::uint32_t)),
                         .blocks = blocks,
                         .level = level};
    commands.push(std::as_bytes(std::span(&push, 1)));
    commands.draw(version.count, drawing.count);
  }
}

}  // namespace

GridTextures gridTextures(Graph& graph, bool even) {
  constexpr std::uint32_t side = gridSide * gridTiles;
  constexpr Extent size{.width = side * 6, .height = side * gridLevels};
  const GraphTexture one = graph.kept("blocos par", size, Format::hdr);
  const GraphTexture two = graph.kept("blocos ímpar", size, Format::hdr);
  return {.now = even ? one : two, .before = even ? two : one};
}

void addBlocks(Graph& graph, const BouncePipelines& pipelines, const FrameInput& input,
               const GridTextures& grid, const ShadowMaps& shadows, std::uint32_t quarter) {
  constexpr std::uint32_t side = gridSide * gridTiles;
  const GraphBuffer blocks = graph.buffer("blocos", blockBytes);
  // A mesma memória serve a um cubo de cada vez.
  for (std::uint32_t level = 0; level < gridLevels; ++level) {
    // Dois pontos por lado de bloco: os cantos de um triângulo não caem entre eles.
    graph.pass({.name = "blocos",
                .fills = {blocks},
                .area = Extent{.width = gridSide * 2, .height = gridSide * 2},
                .draw = [&input, pipelines, blocks, level](Commands& commands) {
                  drawBlocks(commands, input, pipelines.blocks, level, commands.memory(blocks));
                }});
    graph.pass({.name = "luz dos blocos",
                .colors = {{.texture = grid.now,
                            .clear = level == 0 ? std::optional(std::array<float, 4>{}) : std::nullopt}},
                .reads = {grid.before, shadows.sun, shadows.lamps},
                .consults = {blocks},
                .draw = [&input, pipelines, grid, shadows, blocks, level, quarter](Commands& commands) {
                  // Igual a LightPush em shaders/bounce.slang.
                  struct Push {
                    std::uint64_t frame, blocks;
                    std::uint32_t level, quarter;
                  };
                  const Push push{
                      .frame = uploadFrame(
                          commands, input,
                          {.sunShadow = shadows.sun, .lampShadow = shadows.lamps, .gridBefore = grid.before}),
                      .blocks = commands.memory(blocks),
                      .level = level,
                      .quarter = quarter};
                  commands.area({.x = 0, .y = side * level, .width = side * 6, .height = side});
                  commands.use(pipelines.light);
                  commands.push(std::as_bytes(std::span(&push, 1)));
                  commands.draw(6, patches);
                }});
  }
}

GraphTexture addBounce(Graph& graph, const BouncePipelines& pipelines, const FrameInput& input,
                       const GridTextures& grid, const DepthTextures& depth, BounceSizes sizes,
                       BounceTurn turn) {
  // Igual a GatherPush em shaders/bounce.slang.
  struct Push {
    std::uint64_t frame;
    std::uint32_t depth, normals, raw = 0, past = 0, pastAhead = 0, fresh = 0;
  };
  // Essa luz muda devagar de um ponto ao outro: umas 540 linhas bastam em qualquer tela.
  // Contadas na imagem mostrada, para a soma dos quadros sobreviver a uma troca de escala.
  const std::uint32_t part = std::max(2U, (sizes.whole.height + 539) / 540);
  const Extent half{.width = (sizes.whole.width + part - 1) / part,
                    .height = (sizes.whole.height + part - 1) / part};
  const std::array<GraphTexture, 2> sums = {graph.kept("rebatida par", half, Format::hdr),
                                            graph.kept("rebatida ímpar", half, Format::hdr)};
  const std::array<GraphTexture, 2> aheads = {graph.kept("rebatida, distância par", half, Format::motion),
                                              graph.kept("rebatida, distância ímpar", half, Format::motion)};
  const GraphTexture raw = sums.at(turn.even ? 0 : 1);
  const GraphTexture past = sums.at(turn.even ? 1 : 0);
  const GraphTexture pastAhead = aheads.at(turn.even ? 1 : 0);
  graph.pass(
      {.name = "luz rebatida",
       .colors = {{.texture = raw, .clear = {}}, {.texture = aheads.at(turn.even ? 0 : 1), .clear = {}}},
       .reads = {depth.depth, depth.normals, grid.now, past, pastAhead},
       .draw = [=, &input](Commands& commands) {
         const Push push{.frame = uploadFrame(commands, input, {.grid = grid.now}),
                         .depth = commands.texture(depth.depth).index,
                         .normals = commands.texture(depth.normals).index,
                         .past = commands.texture(past).index,
                         .pastAhead = commands.texture(pastAhead).index,
                         .fresh = turn.fresh ? 1U : 0U};
         commands.use(pipelines.gather);
         commands.push(std::as_bytes(std::span(&push, 1)));
         commands.draw(3);
       }});
  const GraphTexture out = graph.texture("luz rebatida suave", sizes.inside, Format::hdr);
  graph.pass({.name = "luz rebatida suave",
              .colors = {{.texture = out, .clear = {}}},
              .reads = {depth.depth, depth.normals, raw},
              .draw = [=, &input](Commands& commands) {
                const Push push{.frame = uploadFrame(commands, input, {}),
                                .depth = commands.texture(depth.depth).index,
                                .normals = commands.texture(depth.normals).index,
                                .raw = commands.texture(raw).index};
                commands.use(pipelines.smooth);
                commands.push(std::as_bytes(std::span(&push, 1)));
                commands.draw(3);
              }});
  return out;
}

}  // namespace adam
