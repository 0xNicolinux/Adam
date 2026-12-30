#include "interface/translator.hpp"

#include <doctest.h>

#include <optional>
#include <string>

namespace {

adam::Translator speaker(const std::string& language) {
  adam::Translator out;
  out.speak({.language = language,
             .phrases = {{"play", {.one = "", .other = "Jogar"}},
                         {"waves", {.one = "{n} onda", .other = "{n} ondas"}}}});
  return out;
}

}  // namespace

TEST_CASE("cada [chave] vira o texto da língua") {
  const adam::Translator pt = speaker("pt");
  std::optional<std::string> missing;
  CHECK(pt.translate("[play]: {{ list[play] }} [não é] [", missing) == "Jogar: {{ list[play] }} [não é] [");
  CHECK(!missing);
  CHECK(pt.translate("[nada] [outra]", missing) == "[nada] [outra]");
  CHECK(missing == "nada");
  missing.reset();
  CHECK(adam::Translator().translate("[play]", missing) == "[play]");  // um jogo sem textos
  CHECK(!missing);
}

TEST_CASE("singular e plural seguem a língua") {
  CHECK(speaker("pt").count("waves", 0) == "0 ondas");
  CHECK(speaker("pt-BR").count("waves", 1) == "1 onda");
  CHECK(speaker("pt").count("waves", 1.5) == "1,5 onda");
  CHECK(speaker("fr").count("waves", 0) == "0 onda");
  CHECK(speaker("en").count("waves", 1.5) == "1.5 ondas");
  CHECK(speaker("pt").count("waves", 12000) == "12.000 ondas");
  CHECK(!speaker("pt").count("nada", 1));
}

TEST_CASE("números com os separadores da língua") {
  CHECK(speaker("pt").number(1234567.891, 2) == "1.234.567,89");
  CHECK(speaker("en").number(1234567.891, 2) == "1,234,567.89");
  CHECK(speaker("pt").number(-0.0004) == "0");
  CHECK(speaker("pt").number(3, 1) == "3,0");
  CHECK(speaker("pt").number(-12.5) == "-12,5");
  CHECK(speaker("pt").number(100) == "100");
}
