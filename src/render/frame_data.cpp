#include "render/frame_data.hpp"

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "gpu/commands.hpp"
#include "gpu/graph.hpp"

namespace adam {

namespace {

// Os endereços do que fica na placa e dos rastros deste quadro.
std::uint64_t uploadWater(Commands& commands, const WaterInput& input, std::uint32_t shadow) {
  WaterData water = input.data;
  const WaterBuffers& buffers = input.buffers;
  water.net = commands.address(buffers.net);
  water.traits = commands.address(buffers.traits);
  water.us = commands.address(buffers.us);
  water.xs = commands.address(buffers.xs);
  water.wakes = commands.upload(std::as_bytes(std::span(input.wakes)));
  water.shadow = shadow;
  return commands.upload(std::as_bytes(std::span(&water, 1)));
}

}  // namespace

std::uint64_t uploadFrame(Commands& commands, const FrameInput& input, std::optional<GraphTexture> atlas,
                          std::optional<GraphTexture> waterShadow) {
  std::vector<ShadowViewData> views;
  views.reserve(input.views.size());
  for (const ShadowView& view : input.views) views.push_back(view.data);
  FrameData frame = input.frame;
  frame.views = commands.upload(std::as_bytes(std::span(views)));
  frame.lamps = commands.upload(std::as_bytes(std::span(input.lamps)));
  frame.lampCount = static_cast<std::uint32_t>(input.lamps.size());
  if (atlas) frame.atlas = commands.texture(*atlas).index;
  if (input.water) {
    frame.sea = 1;
    frame.water = uploadWater(commands, *input.water, waterShadow ? commands.texture(*waterShadow).index : 0);
  }
  FrameData past = input.past.frame;
  if (input.past.water) {
    past.sea = 1;
    past.water = uploadWater(commands, *input.past.water, 0);
  }
  frame.past = commands.upload(std::as_bytes(std::span(&past, 1)));
  return commands.upload(std::as_bytes(std::span(&frame, 1)));
}

}  // namespace adam
