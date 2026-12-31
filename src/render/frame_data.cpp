#include "render/frame_data.hpp"
#include "estado/model.hpp"
#include "render/levels.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "gpu/commands.hpp"
#include "gpu/graph.hpp"
#include "gpu/types.hpp"

namespace adam {

namespace {

// Os endereços do que fica na placa e dos rastros deste quadro.
std::uint64_t uploadWater(Commands& commands, const WaterInput& input, std::uint32_t shadow) {
  std::vector<WaterData> waves = input.waves;
  const WaterBuffers& buffers = input.buffers;
  const std::uint64_t wakes = commands.share(std::as_bytes(std::span(input.wakes)));
  const std::uint64_t hulls = commands.share(std::as_bytes(std::span(input.hulls)));
  for (WaterData& water : waves) {
    water.net = commands.address(buffers.net);
    water.traits = commands.address(buffers.traits);
    water.us = commands.address(buffers.us);
    water.xs = commands.address(buffers.xs);
    water.wakes = wakes;
    water.wakeCount = static_cast<std::uint32_t>(input.wakes.size());
    water.wakeArea = input.wakeArea;
    water.hulls = hulls;
    water.hullCount = static_cast<std::uint32_t>(input.hulls.size());
    water.shadow = shadow;
  }
  return commands.upload(std::as_bytes(std::span(waves)));
}

// A cena que os raios percorrem e o que o shader precisa para pintar o que eles acham.
void uploadRays(Commands& commands, const FrameInput& input, const RayInput& rays, FrameData& frame) {
  std::vector<RayPartData> parts;
  parts.reserve(rays.parts.size());
  for (const RayInput::Part& part : rays.parts) {
    const std::uint64_t vertices =
        part.posed ? commands.memory(rays.skins) +
                         (std::uint64_t{rays.posed.at(*part.posed).row} * posedAcross * sizeof(Vertex))
                   : commands.address(part.vertices);
    parts.push_back({.vertices = vertices,
                     .indices = commands.address(part.indices) + (part.first * sizeof(std::uint32_t)),
                     .instance = part.instance,
                     .own = part.own ? 1U : 0U});
  }
  frame.solids = commands.raised();
  frame.rayParts = commands.upload(std::as_bytes(std::span(parts)));
  frame.instances = commands.share(std::as_bytes(std::span(input.instances)));
}

// Os shaders perguntam antes de ler o mar, a neblina e o resto. Um driver pode ler assim mesmo, com o ramo
// desligado, e o de software cai com um endereço nulo. O que falta aponta então para zeros.
void fillMissing(Commands& commands, FrameData& frame, FrameData& past) {
  static constexpr std::array<std::byte, 4096> nothing{};
  const std::uint64_t zeros = commands.share(nothing);
  const WaterData dry{
      .net = zeros, .traits = zeros, .us = zeros, .xs = zeros, .wakes = zeros, .hulls = zeros};
  const MistData clear{.fogs = zeros};
  const RayPartData bare{.vertices = zeros, .indices = zeros};
  const std::uint64_t sea = commands.upload(std::as_bytes(std::span(&dry, 1)));
  const std::uint64_t air = commands.upload(std::as_bytes(std::span(&clear, 1)));
  const std::uint64_t part = commands.upload(std::as_bytes(std::span(&bare, 1)));
  const auto fill = [](std::uint64_t& address, std::uint64_t with) {
    if (address == 0) address = with;
  };
  for (FrameData* one : {&frame, &past}) {
    fill(one->water, sea);
    fill(one->mist, air);
    fill(one->rayParts, part);
    for (std::uint64_t* address : {&one->lamps, &one->views, &one->clusters, &one->grounds, &one->grid,
                                   &one->decals, &one->decalClusters, &one->ponds, &one->instances})
      fill(*address, zeros);
  }
}

}  // namespace

std::uint64_t uploadFrame(Commands& commands, const FrameInput& input, const FrameTextures& textures) {
  const auto index = [&](std::optional<GraphTexture> texture) {
    return texture ? commands.texture(*texture).index : 0;
  };
  FrameData frame = input.frame;
  frame.sunShadow = index(textures.sunShadow);
  frame.lampShadow = index(textures.lampShadow);
  frame.depth = index(textures.depth);
  frame.occlusion = index(textures.occlusion);
  if (textures.sunShadow) {
    std::vector<ShadowViewData> views;
    views.reserve(input.views.size());
    for (const ShadowView& view : input.views) views.push_back(view.data);
    frame.views = commands.upload(std::as_bytes(std::span(views)));
    frame.lamps = commands.share(std::as_bytes(std::span(input.lamps)));
    frame.clusters = commands.share(std::as_bytes(std::span(input.clusters)));
    frame.lampCount = static_cast<std::uint32_t>(input.lamps.size());
  }
  frame.decalCount = static_cast<std::uint32_t>(input.decals.size());
  frame.decals = commands.share(std::as_bytes(std::span(input.decals)));
  frame.decalClusters = commands.share(std::as_bytes(std::span(input.decalClusters)));
  frame.grounds = commands.share(std::as_bytes(std::span(input.grounds)));
  if (input.water) {
    frame.sea = 1;
    frame.water = uploadWater(commands, *input.water, index(textures.waterShadow));
  }
  frame.pondCount = static_cast<std::uint32_t>(input.ponds.size());
  frame.ponds = commands.share(std::as_bytes(std::span(input.ponds)));
  frame.bounced = index(textures.bounce);
  if (frame.bounce > 0) {
    GridData grid = input.grid;
    grid.atlas = index(textures.grid);
    grid.before = input.past.grid.cells[0] > 0 ? index(textures.gridBefore) : 0;
    frame.grid = commands.upload(std::as_bytes(std::span(&grid, 1)));
  }
  if (input.mist) {
    MistData mist = *input.mist;
    mist.fogs = commands.share(std::as_bytes(std::span(input.fogs)));
    mist.summed = index(textures.mist);
    mist.before = input.past.mist ? index(textures.mistBefore) : 0;
    mist.sunnyBefore = input.past.mist ? index(textures.sunnyBefore) : 0;
    frame.misty = mist.summed != 0 ? 1 : 0;
    frame.mist = commands.upload(std::as_bytes(std::span(&mist, 1)));
  }
  FrameData past = input.past.frame;
  if (input.past.mist) past.mist = commands.upload(std::as_bytes(std::span(&*input.past.mist, 1)));
  if (input.past.grid.cells[0] > 0) {
    past.grid = commands.upload(std::as_bytes(std::span(&input.past.grid, 1)));
  }
  if (input.past.water) {
    past.sea = 1;
    past.water = uploadWater(commands, *input.past.water, 0);
  }
  if (textures.rays && input.rays && commands.raised() != 0) uploadRays(commands, input, *input.rays, frame);
  fillMissing(commands, frame, past);
  frame.past = commands.upload(std::as_bytes(std::span(&past, 1)));
  return commands.upload(std::as_bytes(std::span(&frame, 1)));
}

bool isSolid(const InstanceData& instance) {
  if ((instance.kind >> groundShift) != 0) return true;
  return (instance.image == 0 || (instance.kind & unbroken) != 0) && instance.opacity >= 1 &&
         (instance.kind & softEdge) == 0;
}

ObjectData uploadObjects(Commands& commands, const FrameInput& input) {
  return {.instances = commands.share(std::as_bytes(std::span(input.instances))),
          .order = commands.share(std::as_bytes(std::span(input.order))),
          .bones = commands.share(std::as_bytes(std::span(input.bones)))};
}

std::vector<std::uint64_t> uploadEmitters(Commands& commands, const FrameInput& input) {
  std::vector<std::uint64_t> out;
  out.reserve(input.emitters.size());
  for (std::size_t i = 0; i < input.emitters.size(); ++i) {
    EmitterData data = input.emitters[i];
    if (data.slots > 0) data.legs = commands.share(std::as_bytes(input.showers.at(i).flights));
    out.push_back(commands.upload(std::as_bytes(std::span(&data, 1))));
  }
  return out;
}

void drawObjects(Commands& commands, const WayToDraw& way, const FrameInput& input, const ObjectData& objects,
                 std::uint64_t view, const std::vector<Drawing>& drawings) {
  // Igual a Push em shaders/surfaces.slang e shaders/shadows.slang.
  struct Push {
    std::uint64_t view, instances, vertices, order, bones, holds;
  };
  for (const Drawing& drawing : drawings) {
    const Batch& batch = input.batches.at(drawing.batch);
    const auto own = drawing.solid ? way.solidOwn : way.own;
    const PipelineId common = drawing.solid ? way.solidCommon : way.common;
    commands.use(batch.game != nullptr && own != nullptr ? batch.game->*own : common);
    const Push push{.view = view,
                    .instances = objects.instances,
                    .vertices = commands.address(batch.vertices),
                    .order = objects.order + (drawing.first * sizeof(std::uint32_t)),
                    .bones = objects.bones,
                    .holds = batch.holds ? commands.address(*batch.holds) : 0};
    commands.push(std::as_bytes(std::span(&push, 1)));
    const Level& level = batch.levels[drawing.level];
    commands.drawIndexed(batch.indices, level.first, level.count, drawing.count);
  }
}

}  // namespace adam
