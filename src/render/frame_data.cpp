#include "render/frame_data.hpp"

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "gpu/commands.hpp"
#include "gpu/graph.hpp"

namespace adam {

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
    WaterData water = input.water->data;
    const WaterBuffers& buffers = input.water->buffers;
    water.net = commands.address(buffers.net);
    water.traits = commands.address(buffers.traits);
    water.us = commands.address(buffers.us);
    water.xs = commands.address(buffers.xs);
    water.wakes = commands.upload(std::as_bytes(std::span(input.water->wakes)));
    if (waterShadow) water.shadow = commands.texture(*waterShadow).index;
    frame.sea = 1;
    frame.water = commands.upload(std::as_bytes(std::span(&water, 1)));
  }
  return commands.upload(std::as_bytes(std::span(&frame, 1)));
}

}  // namespace adam
