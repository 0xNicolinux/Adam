#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "estado/schema.hpp"
#include "gpu/graph.hpp"
#include "gpu/types.hpp"
#include "render/matrix.hpp"

namespace adam {

// As structs que a placa lê. Cada uma tem uma igual em shaders/scene.slang.
struct InstanceData {
  std::array<Row, 3> rows, past;
  Vec3 tint;
  float glow = 0;
  std::uint32_t image = 0, relief = 0;
  std::array<std::uint32_t, 2> unused{};
};
static_assert(sizeof(InstanceData) == 128);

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

struct WakeData {
  float x = 0, skin = 0, breadth = 0, strength = 0, time = 0;
  std::uint32_t joined = 0;  // 1 = segue até o próximo da lista
};
static_assert(sizeof(WakeData) == 24);

struct WaterData {
  Vec3 at;
  float age = 0, peel = 0, travel = 0, aging = 0, clarity = 1;
  Vec3 deep;
  float center = 0;
  Vec3 shallow;
  std::uint32_t shadow = 0;
  std::uint32_t ages = 0, points = 0, columns = 0, rows = 0;
  ShadowViewData sun;
  std::uint64_t net = 0, traits = 0, us = 0, xs = 0;
  std::uint32_t traitAges = 0, traitPoints = 0;
  float seabed = 1;
  std::uint32_t wakeCount = 0;
  std::uint64_t wakes = 0;
  std::array<float, 4> wakeArea{};  // menor x e skin, maior x e skin que algum rastro alcança
};
static_assert(sizeof(WaterData) == 248);

struct FrameData {
  Matrix clip;
  std::array<float, 4> sunFrom, sunLight, skyLight, groundLight;
  std::uint64_t lamps = 0, views = 0;
  std::uint32_t lampCount = 0, atlas = 0;
  std::uint64_t water = 0;
  std::array<float, 4> eye{}, right{}, up{}, forward{}, backdrop{}, zenith{};
  std::uint32_t dome = 0, shapes = 0;
  float time = 0;
  std::uint32_t sea = 0;
  std::array<float, 2> jitter{};
  std::uint64_t past = 0;
};
static_assert(sizeof(FrameData) == 288);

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

// O que da água fica na placa de um quadro para o outro.
struct WaterBuffers {
  BufferId net, traits, us, xs, indices;
  std::uint32_t indexCount = 0;
};
struct WaterInput {
  WaterData data;
  std::vector<WakeData> wakes;
  WaterBuffers buffers;
};

// O que o antisserrilhado precisa saber do quadro anterior.
struct PastFrame {
  FrameData frame;
  std::optional<WaterInput> water;
};

// Um quadro pronto para as passadas.
struct FrameInput {
  FrameData frame;
  PastFrame past;
  std::vector<InstanceData> instances;
  std::vector<Batch> batches;
  std::vector<LampData> lamps;
  std::vector<ShadowView> views;
  std::optional<WaterInput> water;
  Vec3 backdrop;
  float exposure = 1;
};

class Commands;
// Envia o quadro à placa e devolve o endereço dele. As imagens são as que a passada declarou que lê.
[[nodiscard]] std::uint64_t uploadFrame(Commands& commands, const FrameInput& input,
                                        std::optional<GraphTexture> atlas,
                                        std::optional<GraphTexture> waterShadow);

// Parâmetros comuns às passadas que desenham a cena.
struct ScenePush {
  std::uint64_t view = 0;
  std::uint64_t instances = 0;
  std::uint64_t vertices = 0;
};

}  // namespace adam
