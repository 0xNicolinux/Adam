#include <doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "animacao/pose.hpp"
#include "estado/model.hpp"
#include "estado/schema.hpp"
#include "estado/space.hpp"
#include "glb.hpp"
#include "jogo/model_reader.hpp"
#include "must.hpp"

namespace {

using adam::Layer;
using adam::ModelFile;
using adam::Placed;
using adam::Quat;
using adam::Vec3;

constexpr float quarter = 1.57079633F;

float far(Vec3 a, Vec3 b) { return adam::length(a - b); }

ModelFile arm() { return must(adam::readModel(armGlb())); }

}  // namespace

TEST_CASE("um giro vai do repouso ao alvo pelo caminho mais curto") {
  const Quat turn = adam::around({0, 0, 1}, quarter);
  CHECK(far(turn * Vec3{1, 0, 0}, {0, 1, 0}) < 1e-5F);
  CHECK(far(adam::between({1, 0, 0}, {0, 3, 0}) * Vec3{1, 0, 0}, {0, 1, 0}) < 1e-5F);
  // De frente para trás qualquer eixo serve, mas algum tem de servir.
  CHECK(far(adam::between({1, 0, 0}, {-1, 0, 0}) * Vec3{1, 0, 0}, {-1, 0, 0}) < 1e-5F);
  const Quat other{-turn.x, -turn.y, -turn.z, -turn.w};
  CHECK(far(adam::mix(Quat{}, other, 0.5F) * Vec3{1, 0, 0}, {std::sqrt(0.5F), std::sqrt(0.5F), 0}) < 1e-3F);
}

TEST_CASE("um .glb vira malha, ossos e movimentos") {
  const ModelFile model = arm();
  REQUIRE(model.parts.size() == 1);
  const adam::ModelPart& part = model.parts[0];
  CHECK(part.vertices.size() == 3);
  CHECK(part.indices == std::vector<std::uint32_t>{0, 1, 2});
  CHECK(part.tint.y == doctest::Approx(0.5F));
  CHECK(part.gloss == doctest::Approx(0.6F));
  CHECK(part.soft == doctest::Approx(0.5F));
  // Pesos que somavam dois passam a somar um.
  CHECK(part.holds[2].weights == std::array<std::uint16_t, 4>{32768, 32768, 0, 0});
  REQUIRE(model.joints.size() == 4);
  CHECK(model.joints[must(model.joints[3].parent)].name == "ombro");
  std::size_t hand = 0;
  while (model.joints.at(hand).name != "mao") ++hand;
  CHECK(model.joints[hand].planted);
  REQUIRE(model.clips.size() == 1);
  CHECK(model.clips[0].frames == 61);
}

TEST_CASE("um .glb estragado explica o que falta") {
  const std::string good = armGlb();
  CHECK_FALSE(adam::readModel("").has_value());
  CHECK_FALSE(adam::readModel(good.substr(0, good.size() - 40)).has_value());
  std::string wrong = good;
  wrong.replace(wrong.find("\"to\":\"cotovelo\""), 15, "\"to\":\"joelhoXX\"");
  const auto read = adam::readModel(wrong);
  REQUIRE_FALSE(read.has_value());
  CHECK(read.error().message.contains("joelhoXX"));
}

TEST_CASE("em repouso, nenhum vértice sai do lugar") {
  const ModelFile model = arm();
  const auto bones = adam::bonesOf(model, adam::blendLayers(model, {}));
  for (const adam::Rows& bone : bones) {
    for (std::size_t row = 0; row < 3; ++row) {
      for (std::size_t i = 0; i < 4; ++i) CHECK(bone.at(row).at(i) == doctest::Approx(row == i ? 1 : 0));
    }
  }
}

TEST_CASE("um movimento para no fim, ou volta ao começo") {
  const ModelFile model = arm();
  const adam::Clip& clip = model.clips[0];
  const auto angle = [&](double moment, bool loops) {
    for (const Placed& at : adam::sampleClip(clip, moment, loops)) {
      if (at.turn.z != 0) return 2 * std::asin(at.turn.z);
    }
    return 0.0F;
  };
  CHECK(angle(0.5, false) == doctest::Approx(quarter / 2).epsilon(0.001));
  CHECK(angle(9, false) == doctest::Approx(quarter).epsilon(0.001));
  CHECK(angle(-3, false) == doctest::Approx(0));
  CHECK(angle(1.25, true) == doctest::Approx(quarter / 4).epsilon(0.001));
}

TEST_CASE("a ponta do membro chega ao alvo sem esticar os ossos") {
  const ModelFile model = arm();
  std::size_t hand = 0;
  while (model.joints.at(hand).name != "mao") ++hand;
  const std::size_t elbow = must(model.joints[hand].parent);
  for (const Vec3 goal : {Vec3{1, 1, 0}, Vec3{-0.3F, 0.9F, 0.7F}, Vec3{0, -1.5F, 0}}) {
    std::vector<Placed> local;
    local.reserve(model.joints.size());
    for (const adam::Joint& joint : model.joints) local.push_back(joint.rest);
    const Quat turn = adam::around({0, 1, 0}, 0.4F);
    adam::reachFor(model, local, hand, {.turn = turn, .at = goal});
    const auto placed = adam::inModel(model, local);
    CHECK(far(placed[hand].at, goal) < 1e-3F);
    CHECK(far(placed[hand].turn * Vec3{1, 0, 0}, turn * Vec3{1, 0, 0}) < 1e-3F);
    CHECK(adam::length(placed[elbow].at) == doctest::Approx(1));
    CHECK(far(placed[hand].at, placed[elbow].at) == doctest::Approx(1));
  }
}

TEST_CASE("a dobra sobe até a altura pedida e a mão fica onde estava") {
  const ModelFile model = arm();
  std::size_t hand = 0;
  while (model.joints.at(hand).name != "mao") ++hand;
  const std::size_t elbow = must(model.joints[hand].parent);
  std::vector<Placed> local;
  local.reserve(model.joints.size());
  for (const adam::Joint& joint : model.joints) local.push_back(joint.rest);
  const Vec3 goal{1.2F, 0.1F, 0.3F};
  adam::reachFor(model, local, hand, {.turn = {}, .at = goal});
  const float before = adam::inModel(model, local)[elbow].at.y;
  for (const float low : {before - 0.1F, before + 0.2F, 5.0F}) {
    std::vector<Placed> lifted = local;
    adam::liftBend(model, lifted, hand, low);
    const auto placed = adam::inModel(model, lifted);
    CHECK(far(placed[hand].at, goal) < 2e-3F);
    CHECK(adam::length(placed[elbow].at) == doctest::Approx(1));
    CHECK(placed[elbow].at.y >= std::min(low, 0.6F) - 2e-3F);
    if (low < before) CHECK(placed[elbow].at.y == doctest::Approx(before));
  }
}

TEST_CASE("na mistura, a mão que pisa fica na média do que os movimentos pediram") {
  const ModelFile model = arm();
  std::size_t hand = 0;
  while (model.joints.at(hand).name != "mao") ++hand;
  const Layer still{.clip = &model.clips[0], .moment = 0, .weight = 3};
  const Layer bent{.clip = &model.clips[0], .moment = 1, .weight = 1};
  const std::array both{still, bent};
  const Vec3 a = adam::blendLayers(model, {&still, 1})[hand].at;
  const Vec3 b = adam::blendLayers(model, {&bent, 1})[hand].at;
  CHECK(far(a, b) > 0.5F);
  CHECK(far(adam::blendLayers(model, both)[hand].at, a * 0.75F + b * 0.25F) < 2e-3F);
}

TEST_CASE("o osso auxiliar faz metade da dobra") {
  const ModelFile model = arm();
  std::size_t middle = 0;
  while (model.joints.at(middle).name != "meio") ++middle;
  const Layer bent{.clip = &model.clips[0], .moment = 1, .weight = 1};
  auto placed = adam::blendLayers(model, {&bent, 1});
  adam::placeHelpers(model, placed);
  CHECK(far(placed[middle].turn * Vec3{1, 0, 0}, {std::sqrt(0.5F), std::sqrt(0.5F), 0}) < 1e-3F);
}

TEST_CASE("quem alcança algo vai até lá na medida do aperto") {
  const ModelFile model = arm();
  std::size_t hand = 0;
  while (model.joints.at(hand).name != "mao") ++hand;
  const Vec3 rest = adam::blendLayers(model, {})[hand].at;
  const Vec3 goal{0.9F, 1.1F, 0.6F};
  const auto handAt = [&](float grip) {
    const adam::Posture posture{.reaches = {{.tip = hand, .goal = goal, .grip = grip}}};
    return adam::blendLayers(model, {}, posture)[hand].at;
  };
  CHECK(far(handAt(0), rest) < 1e-5F);
  CHECK(far(handAt(1), goal) < 2e-3F);
  CHECK(far(handAt(0.5F), (rest + goal) * 0.5F) < 2e-3F);
}

TEST_CASE("a cabeça se vira para o que olha, mas não dá a volta no pescoço") {
  ModelFile model;
  model.joints = {{.name = "chao"},
                  {.name = "peito", .parent = 0, .rest = {.at = {0, 1, 0}}},
                  {.name = "cabeca", .parent = 1, .rest = {.at = {0, 0.5F, 0}}}};
  model.joints[1].gaze = 0.3F;
  model.joints[2].gaze = 1;
  const auto front = [&](Vec3 gaze, float heed) {
    const adam::Posture posture{.gaze = gaze, .heed = heed};
    return adam::blendLayers(model, {}, posture)[2].turn * Vec3{0, 0, 1};
  };
  CHECK(far(front({5, 1.5F, 5}, 0), {0, 0, 1}) < 1e-5F);
  CHECK(far(front({5, 1.5F, 5}, 1), adam::normalized(Vec3{1, 0, 1})) < 0.02F);
  const float behind = std::acos(front({0.5F, 1.5F, -5}, 1).z);
  CHECK(behind <= adam::widestGaze + 0.01F);
  CHECK(behind > 0.5F);
}

TEST_CASE("um .glb traz os fios e o corpo em que eles esbarram") {
  const ModelFile model = arm();
  REQUIRE(model.strands.size() == 1);
  CHECK(model.capsules.size() == 1);
  CHECK(model.ties.size() == 1);
  CHECK(model.strands[0].beads.size() == 2);
  CHECK(model.strands[0].beads[1].stray == doctest::Approx(0.5F));
  std::string wrong = armGlb();
  wrong.replace(wrong.find("\"hits\":[0]"), 10, "\"hits\":[7]");
  CHECK_FALSE(adam::readModel(wrong).has_value());
}
