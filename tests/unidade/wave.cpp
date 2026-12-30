#include "estado/wave.hpp"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <vector>

#include "estado/schema.hpp"
#include "estado/space.hpp"
#include "must.hpp"
#include "render/frame_data.hpp"
#include "render/scene.hpp"
#include "render/stages.hpp"
#include "render/water.hpp"

namespace {

using adam::Vec3;

// Um tubo parado: o lábio passa por cima do pé da parede.
adam::WaveShape tube() {
  const std::vector<Vec3> age = {{-12, 0, 0},   {-8, 0, 0}, {-3, 2, 0}, {0, 3.2F, 0}, {3, 2, 1}, {2, 2, 0},
                                 {-0.5F, 2, 0}, {0, 0, 0},  {4, 0, 0},  {8, 0, 0},    {12, 0, 0}};
  return must(adam::WaveShape::build({age, age}));
}

}  // namespace

TEST_CASE("a normal e as inclinações batem com a forma") {
  const adam::WaveShape shape = tube();
  constexpr double small = 1e-5;
  for (int i = 0; i < 26; ++i) {
    const double u = 0.3 + (0.37 * i);
    const auto low = shape.sample(u - small, 0.4);
    const auto here = shape.sample(u, 0.4);
    const auto high = shape.sample(u + small, 0.4);
    CHECK(here.acrossByU == doctest::Approx((high.across - low.across) / (2 * small)).epsilon(1e-3));
    CHECK(here.heightByU == doctest::Approx((high.height - low.height) / (2 * small)).epsilon(1e-3));
  }
}

TEST_CASE("um passo na água muda o skin no mesmo tanto") {
  const adam::WaveShape shape = tube();
  for (int i = 0; i < 26; ++i) {
    const double u = 0.3 + (0.37 * i);
    const auto here = shape.sample(u, 0.4);
    const double pace = std::hypot(here.acrossByU, here.heightByU);
    CHECK((shape.skin(u + 0.1, 0.4) - shape.skin(u - 0.1, 0.4)) / 0.2 == doctest::Approx(pace).epsilon(0.08));
  }
  CHECK(shape.skin(10, 0.4) == doctest::Approx(shape.sample(10, 0.4).across));
  CHECK(shape.skin(15, 0.4) - shape.skin(10, 0.4) == doctest::Approx(5));
}

TEST_CASE("fora do corte o mar é plano e sem emenda") {
  const adam::WaveShape shape = tube();
  const adam::Wave wave{.shape = &shape, .at = {0, 1, 0}, .age = 0.5, .peel = 0.1};
  const auto far = adam::wavePoint(wave, 40, 3);
  CHECK(far.at.y == doctest::Approx(1));
  CHECK(far.normal.y == doctest::Approx(1));
  CHECK(adam::waveNear(wave, far.at, {}) == doctest::Approx(40).epsilon(1e-4));
  CHECK(shape.sample(10.001, 0).across - shape.sample(10, 0).across == doctest::Approx(0.001));
}

TEST_CASE("uma onda maior é a mesma onda, ampliada") {
  const adam::WaveShape shape = tube();
  const adam::Wave small{.shape = &shape, .at = {}, .age = 0.5, .peel = 0.1};
  adam::Wave big = small;
  big.size = 1.5;
  for (const double u : {2.0, 6.3, 8.9, 10.0}) {
    const auto a = adam::wavePoint(small, u, 0);
    const auto b = adam::wavePoint(big, u, 0);
    CHECK(b.at.y == doctest::Approx(a.at.y * 1.5F));
    CHECK(b.at.z == doctest::Approx(a.at.z * 1.5F));
    CHECK(b.skin == doctest::Approx(a.skin * 1.5));
    CHECK(adam::waveNear(big, b.at, u) == doctest::Approx(u).epsilon(0.001));
  }
  // Depois da ponta o mar é plano nos dois, metro a metro.
  CHECK(adam::wavePoint(big, 15, 0).at.z - adam::wavePoint(big, 10, 0).at.z == doctest::Approx(5));
}

TEST_CASE("cada onda tem a sua parte do mar, da praia para trás") {
  const adam::WaveShape shape = tube();
  const adam::Wave back{.shape = &shape, .at = {0, 0, -50}, .id = {.slot = 1, .generation = 1}};
  const adam::Wave front{.shape = &shape, .at = {}, .size = 2, .id = {.slot = 2, .generation = 1}};
  const auto sea = must(adam::arrange({back, front}));
  CHECK(sea[0].id.slot == 2);
  CHECK(sea[0].low == doctest::Approx(-31));  // entre -24, onde a da frente começa, e -38
  CHECK(sea[1].high == sea[0].low);
  adam::Wave crossed = back;
  crossed.aside = 1;
  crossed.facing = 0;
  CHECK_FALSE(adam::arrange({front, crossed}).has_value());
}

TEST_CASE("dentro do tubo há água acima, e o chão não se confunde com o teto") {
  const adam::WaveShape shape = tube();
  const adam::Wave wave{.shape = &shape, .at = {}, .age = 0.5, .peel = 0};
  const auto floor = adam::wavePoint(wave, 7.4, 0);
  const Vec3 above{floor.at.x, floor.at.y + 0.1F, floor.at.z};
  const auto room = adam::waveOver(wave, above);
  REQUIRE(room.has_value());
  CHECK(room.value_or(0) > 1);
  // O ponto a essa distância está na água do teto, virado para baixo.
  const Vec3 roof{above.x, above.y + static_cast<float>(room.value_or(0)), above.z};
  const auto touched = adam::wavePoint(wave, adam::waveNear(wave, roof, {}), 0);
  CHECK(std::abs(touched.at.y - roof.y) < 0.02);
  CHECK(touched.normal.y < 0);
  CHECK(adam::waveNear(wave, roof, 7.4) > 5.9);
  CHECK_FALSE(adam::waveOver(wave, adam::wavePoint(wave, 9, 0).at).has_value());
}

TEST_CASE("só a ponta do lábio se desfia, e só quando ela pende") {
  const adam::WaveTraits hanging = adam::measure(tube());
  const auto tip = std::ranges::max_element(hanging.list, {}, &adam::WaveTraits::Point::lip);
  CHECK(tip->lip > 0.5F);
  CHECK(tip->thickness < 1);
  const std::vector<Vec3> swell = {{-12, 0, 0}, {-6, 1, 0}, {0, 3, 0}, {6, 1, 0}, {12, 0, 0}};
  const adam::WaveTraits calm = adam::measure(must(adam::WaveShape::build({swell, swell})));
  CHECK(std::ranges::all_of(calm.list, [](const adam::WaveTraits::Point& p) { return p.lip == 0; }));
}

TEST_CASE("o borrifo solto na superfície continua por cima da onda que passa por ele") {
  const adam::WaveShape shape = tube();
  const adam::Wave wave{.shape = &shape, .at = {0, 0, 0}, .age = 0.5, .travel = 5};
  adam::Scene scene;
  scene.view = {.eye = {0, 3, 20}, .toward = {0, 0, 0}, .lens = 45};
  // Meio segundo depois de nascer, com a onda 2,5 m mais perto da praia.
  const auto stageOf = [&](adam::Vec3 born) {
    adam::FrameInput input;
    input.water.emplace();
    input.water->sea = {wave};
    input.emitters = {{.at = born, .rate = 60, .phase = 0, .newest = 30, .last = 0}};
    input.veils = {{.emitter = 0, .count = 1, .at = born}};
    adam::setStages(scene, input);
    return input.veils.front().stage;
  };
  adam::Wave then = wave;
  then.at.z -= 2.5F;
  const Vec3 skin = adam::wavePoint(then, 7.2, 0).at;  // no raso, na frente da parede que vem
  const adam::WavePoint now = adam::wavePoint(wave, adam::waveNear(wave, skin, {}), 0);
  CHECK(dot(now.at - skin, now.normal) > 0.15F);  // agora ele está dentro da onda
  CHECK(stageOf(skin) == adam::Veil::last);
  CHECK(stageOf(adam::wavePoint(then, 1.5, 0).at - Vec3{0, 0.8F, 0}) == 0);  // bolhas de quem está no fundo
}
