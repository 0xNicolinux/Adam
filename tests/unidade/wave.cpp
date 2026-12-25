#include "estado/wave.hpp"

#include <doctest.h>

#include <cmath>
#include <vector>

#include "estado/schema.hpp"
#include "must.hpp"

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
