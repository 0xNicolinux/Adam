#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>

#include "base/image.hpp"
#include "estado/model.hpp"
#include "gpu/commands.hpp"
#include "gpu/graph.hpp"
#include "gpu/types.hpp"
#include "render/frame_data.hpp"
#include "render/passes/passes.hpp"

namespace adam {

void addRaise(Graph& graph, PipelineId pose, FrameInput& input) {
  if (!input.rays) return;
  RayInput& rays = *input.rays;
  Raise raise{.shaped = {}, .placed = rays.placed};
  if (!rays.posed.empty()) {
    constexpr std::size_t perRow = std::size_t{posedAcross} * sizeof(Vertex);
    rays.skins = graph.buffer("vértices em pose", rays.rows * perRow);
    graph.pass({.name = "poses para os raios",
                .colors = {},
                .depth = {},
                .reads = {},
                .fills = {rays.skins},
                .area = Extent{.width = posedAcross, .height = rays.rows},
                .draw = [&input, pose](Commands& commands) {
                  // Igual a Push em shaders/poses.slang.
                  struct Push {
                    std::uint64_t vertices, bones, holds, posed;
                    std::uint32_t first, corners, row, across;
                  };
                  const std::uint64_t bones = commands.upload(std::as_bytes(std::span(input.bones)));
                  commands.use(pose);
                  for (const PosedMesh& mesh : input.rays->posed) {
                    const Batch& batch = input.batches.at(mesh.batch);
                    const Push push{.vertices = commands.address(batch.vertices),
                                    .bones = bones,
                                    .holds = commands.address(*batch.holds),
                                    .posed = commands.memory(input.rays->skins) + (mesh.row * perRow),
                                    .first = input.instances.at(mesh.instance).bones,
                                    .corners = batch.corners,
                                    .row = mesh.row,
                                    .across = posedAcross};
                    commands.push(std::as_bytes(std::span(&push, 1)));
                    commands.clip({.x = 0,
                                   .y = mesh.row,
                                   .width = posedAcross,
                                   .height = (batch.corners + posedAcross - 1) / posedAcross});
                    commands.draw(3);
                  }
                }});
    raise.shaped.reserve(rays.posed.size());
    for (const PosedMesh& mesh : rays.posed) {
      const Batch& batch = input.batches.at(mesh.batch);
      raise.shaped.push_back({.vertices = rays.skins,
                              .start = mesh.row * perRow,
                              .stride = sizeof(Vertex),
                              .corners = batch.corners,
                              .indices = batch.indices,
                              .first = mesh.level.first,
                              .count = mesh.level.count});
    }
  }
  graph.pass({.name = "cena dos raios", .colors = {}, .depth = {}, .reads = {}, .raise = std::move(raise)});
}

}  // namespace adam
