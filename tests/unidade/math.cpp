#include "base/math.hpp"

#include <doctest.h>

TEST_CASE("contas próprias dão o valor certo") {
  CHECK(adam::sin(1) == doctest::Approx(0.8414709848078965).epsilon(1e-15));
  CHECK(adam::cos(1) == doctest::Approx(0.5403023058681398).epsilon(1e-15));
  CHECK(adam::atan2(1, -1) == doctest::Approx(2.356194490192345).epsilon(1e-15));
}
