#include "app/shader_words.hpp"

#include <doctest.h>

using adam::shaderWords;

TEST_CASE("o erro do compilador de shaders vira português") {
  CHECK(shaderWords("undefined identifier 'vec3'.") == "nome desconhecido: vec3");
  CHECK(shaderWords("'xyw' is not a member of 'vector<float,3>'.") == "float3 não tem xyw");
  CHECK(shaderWords("expected an expression of type 'vector<float,3>', got 'matrix<float,2,2>'") ==
        "aqui vai um float3, e veio um float2x2");
  CHECK(shaderWords("unexpected '}', expected identifier") == "veio '}' onde devia vir um nome");
  CHECK(shaderWords("not enough arguments to call (got 1, expected 2)") ==
        "faltam valores na chamada: são 2, e vieram 1");
  CHECK(shaderWords("some new thing") == "o compilador de shaders disse, em inglês: some new thing");
}
