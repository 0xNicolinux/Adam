#include "animacao/strands.hpp"

#include <doctest.h>

#include <cstddef>
#include <string>
#include <vector>

#include "animacao/pose.hpp"
#include "estado/model.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"

namespace {

using adam::ModelFile;
using adam::Placed;
using adam::Vec3;

constexpr float gap = 0.1F;

// Um fio deitado de cinco pontos, a um metro do chão: o primeiro está preso, e os outros não têm força.
ModelFile rope() {
  ModelFile model;
  model.joints = {{.name = "corpo"}};
  model.strands.resize(1);
  for (std::size_t i = 0; i < 5; ++i) {
    model.joints.push_back(
        {.name = std::to_string(i), .parent = 0, .rest = {.at = {gap * static_cast<float>(i), 1, 0}}});
    model.strands[0].beads.push_back({.joint = i + 1, .pull = i == 0 ? -1.0F : 0.0F});
  }
  model.strands[0].calm = 4;
  return model;
}

std::vector<Placed> after(const ModelFile& model, adam::Strands& strands, int steps,
                          const Placed& figure = {}) {
  std::vector<Placed> placed;
  for (int i = 0; i < steps; ++i) {
    placed = adam::blendLayers(model, {});
    strands.step(model, figure, placed);
  }
  return placed;
}

}  // namespace

TEST_CASE("um fio solto pende de onde está preso, sem esticar") {
  const ModelFile model = rope();
  adam::Strands strands;
  const auto placed = after(model, strands, 240);
  CHECK(adam::length(placed[1].at - Vec3{0, 1, 0}) < 1e-5F);
  for (std::size_t i = 2; i < placed.size(); ++i) {
    CHECK(adam::length(placed[i].at - placed[i - 1].at) == doctest::Approx(gap).epsilon(0.03));
  }
  CHECK(adam::length(placed[5].at - Vec3{0, 1 - (4 * gap), 0}) < 0.03F);
}

TEST_CASE("o fio esbarra no corpo em vez de atravessar") {
  ModelFile model = rope();
  model.capsules = {{.joint = 0, .a = {0.05F, 0.8F, -1}, .b = {0.05F, 0.8F, 1}, .radius = 0.12F}};
  model.strands[0].hits = {0};
  model.strands[0].radius = 0.01F;
  adam::Strands strands;
  for (const Placed& at : after(model, strands, 240)) {
    if (at.at.y < 0.1F) continue;  // a raiz
    CHECK(adam::length(Vec3{at.at.x - 0.05F, at.at.y - 0.8F, 0}) > 0.12F);
  }
}

TEST_CASE("o vento leva o fio, e quem tem força volta à pose") {
  ModelFile model = rope();
  model.strands[0].air = 8;
  adam::Strands strands;
  strands.blow({0, 0, 12});
  CHECK(after(model, strands, 240)[5].at.z > 0.2F);

  for (adam::Bead& bead : model.strands[0].beads) {
    if (bead.pull >= 0) bead.pull = 6;
  }
  adam::Strands stiff;
  // Em pé, quem tem força fica exatamente na pose: a forma de repouso já conta com o peso.
  CHECK(adam::length(after(model, stiff, 240)[5].at - Vec3{4 * gap, 1, 0}) < 1e-3F);
}

TEST_CASE("um corte não chicoteia o fio, e um corpo que anda o deixa para trás") {
  const ModelFile model = rope();
  adam::Strands strands;
  const Vec3 rest = after(model, strands, 240)[5].at;
  const Vec3 moved = after(model, strands, 1, {.at = {100, 0, 0}})[5].at;
  CHECK(adam::length(moved - rest) < 0.3F);

  adam::Strands runner;
  static_cast<void>(after(model, runner, 240));
  std::vector<Placed> placed;
  for (int i = 1; i <= 6; ++i)
    placed = after(model, runner, 1, {.at = {0.05F * static_cast<float>(i), 0, 0}});
  CHECK(placed[5].at.x < rest.x - 0.02F);
}
