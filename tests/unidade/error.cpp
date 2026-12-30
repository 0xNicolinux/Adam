#include "base/error.hpp"

#include <doctest.h>

TEST_CASE("erro mostra só o que se sabe do lugar") {
  CHECK(adam::Error{"falhou"}.text() == "falhou");
  CHECK(adam::Error{"falhou", "jogo.luau"}.text() == "jogo.luau: falhou");
  CHECK(adam::Error{"falhou", "jogo.luau", 12}.text() == "jogo.luau:12: falhou");
}
