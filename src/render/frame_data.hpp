#pragma once
#include <array>
#include <cstdint>
#include <vector>

#include "estado/schema.hpp"
#include "gpu/types.hpp"
#include "render/matrix.hpp"

namespace adam {

// As structs que a placa lê. Cada uma tem uma igual em shaders/scene.slang.
struct InstanceData {
  std::array<Row, 3> rows;
  Vec3 tint;
  float glow = 0;
  std::uint32_t image = 0, relief = 0;
  std::array<std::uint32_t, 2> unused{};
};
static_assert(sizeof(InstanceData) == 80);

struct ShadowViewData {
  Matrix matrix;
  std::array<float, 4> tile;
  std::array<float, 4> texel;
};
static_assert(sizeof(ShadowViewData) == 96);

struct LampData {
  Vec3 at;
  float reach = 0;
  Vec3 light;
  std::uint32_t firstView = 0;
};
static_assert(sizeof(LampData) == 32);

struct FrameData {
  Matrix clip;
  std::array<float, 4> sunFrom, sunLight, skyLight, groundLight;
  std::uint64_t lamps = 0, views = 0;
  std::uint32_t lampCount = 0, atlas = 0;
  std::array<std::uint32_t, 2> unused{};
};
static_assert(sizeof(FrameData) == 160);

// Uma vista de sombra: a matriz e o pedaço do atlas em que ela é desenhada.
struct ShadowView {
  ShadowViewData data;
  Rect tile;
};

// Todos os objetos do mesmo modelo, desenhados de uma vez.
struct Batch {
  BufferId vertices, indices;
  std::uint32_t indexCount = 0, first = 0, count = 0;
};

// Um quadro pronto para as passadas.
struct FrameInput {
  FrameData frame;
  std::vector<InstanceData> instances;
  std::vector<Batch> batches;
  std::vector<LampData> lamps;
  std::vector<ShadowView> views;
  Vec3 backdrop;
  float exposure = 1;
};

// Parâmetros comuns às passadas que desenham a cena.
struct ScenePush {
  std::uint64_t view = 0;
  std::uint64_t instances = 0;
  std::uint64_t vertices = 0;
};

}  // namespace adam
