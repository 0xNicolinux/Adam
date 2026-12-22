#include "runtime/timing.hpp"
#include <stdexcept>
static void expect(bool ok, const char *why) {
  if (!ok)
    throw std::runtime_error(why);
}
int main() {
  adam::FramePacer pacer(1000);
  expect(pacer.delay(1000) == 16666667, "primeiro quadro");
  expect(pacer.delay(17000000) == 1000 + 2 * 16666667 - 17000000, "cadência");
  expect(pacer.delay(900000000) == 0, "atraso");
  expect(pacer.delay(900000000) == 16666667, "sem recuperar o atraso");

  adam::FixedStep clock(0);
  auto steps = [&](uint64_t now) {
    clock.advance(now);
    int n = 0;
    while (clock.consume())
      ++n;
    return n;
  };
  expect(steps(10000000) == 0, "acumula frações");
  expect(steps(20000000) == 1, "um passo");
  expect(steps(120000000) == 6, "devolve o resto");
  expect(steps(10000000000) == 15, "limite de 0,25 s");
}
