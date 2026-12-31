#pragma once
#include <cstdint>
#include <span>

#include "base/error.hpp"
#include "gpu/gpu.hpp"
#include "gpu/types.hpp"
#include "render/frame_data.hpp"
#include "render/passes/passes.hpp"

namespace adam {

// O jeito de desenhar objetos com o SPIR-V de surfaces, shadows e bounce.slang, em shaders, com ou sem as
// funções de um jogo dentro.
struct ObjectCode {
  std::span<const std::uint32_t> surfaces, shadows, blocks;
  std::span<const std::uint32_t> veils = {};  // vazio: surfaces
};
[[nodiscard]] Result<GamePipelines> makeObjects(Gpu& gpu, const ObjectCode& code);
// E com o de shaders/screens.slang.
[[nodiscard]] Result<PipelineId> makeScreen(Gpu& gpu, std::span<const std::uint32_t> code);

// Um jeito de desenhar para cada passada, com os shaders já compilados.
struct Pipelines {
  ShadowPipelines shadows;
  PipelineId depth, surfaces, sky, temporal, tones, poses;
  CloudPipelines clouds;
  ShutterPipelines shutter;
  FocusPipelines focus;
  OcclusionPipelines occlusion;
  BouncePipelines bounce;
  MirrorPipelines mirrors;
  MistPipelines mist;
  PoolPipelines pools;
  BloomPipelines bloom;
  VeilPipelines veils;
  WaterPipelines water;
  OverlayPipelines overlay;

  // Os da água só existem se o jogo tiver uma onda.
  static Result<Pipelines> make(Gpu& gpu, bool withWater);
};

}  // namespace adam
