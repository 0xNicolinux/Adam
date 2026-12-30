#include "jogo/controls.hpp"

#include <doctest.h>

#include <map>
#include <string>
#include <vector>

#include "estado/schema.hpp"
#include "jogo/player.hpp"
#include "must.hpp"
#include "script/tables.hpp"

namespace {

using Names = std::vector<std::string>;

adam::Controls controls() {
  return must(adam::readControls("controls.luau", R"(return {
    jump = { "Space", "pad:a" },
    dive = { "S" },
    steer = { minus = { "Left" }, plus = { "Right" }, axis = { "pad:leftx" } },
  })"));
}

adam::Input press(std::map<std::string, float> held) {
  return adam::readInput(controls(), [&](const std::string& name) { return held[name]; });
}

}  // namespace

TEST_CASE("botões viram ações") {
  CHECK(press({}) == adam::Input{{"steer", 0.0}});
  CHECK(press({{"pad:a", 1.0F}}) == adam::Input{{"jump", true}, {"steer", 0.0}});
  CHECK(press({{"Left", 1.0F}}) == adam::Input{{"steer", -1.0}});
  CHECK(press({{"pad:leftx", 0.5F}}) == adam::Input{{"steer", 0.5}});
  // Teclado e alavanca juntos não passam do limite, e lados opostos se anulam.
  CHECK(press({{"pad:leftx", 0.5F}, {"Right", 1.0F}}) == adam::Input{{"steer", 1.0}});
  CHECK(press({{"Left", 1.0F}, {"Right", 1.0F}}) == adam::Input{{"steer", 0.0}});
}

TEST_CASE("um botão desconhecido é dito com a ação dele") {
  const auto known = [](const std::string& name) { return name != "pad:a"; };
  const auto done = adam::checkControls(controls(), known);
  REQUIRE(!done);
  CHECK(done.error().text() == "controls.luau: jump: não conheço o botão pad:a");
  CHECK(!adam::readControls("controls.luau", "return { jump = 3 }"));
  CHECK(!adam::readControls("controls.luau", "return { jump = { \"A\", plus = { \"B\" } } }"));
}

TEST_CASE("trocar um botão") {
  adam::Controls now = controls();
  adam::rebind(now, "jump", "K");
  CHECK(now["jump"].press == Names{"pad:a", "K"});  // o do controle continua
  adam::rebind(now, "dive", "K");                   // já era de jump, que fica com o antigo
  CHECK(now["dive"].press == Names{"K"});
  CHECK(now["jump"].press == Names{"pad:a", "S"});
  adam::rebind(now, "steer-", "Q");
  CHECK(now["steer"].minus == Names{"Q"});
  CHECK(now["steer"].plus == Names{"Right"});
  adam::rebind(now, "nada", "Z");
  CHECK(!adam::usesButton(now, "Z"));
  CHECK(adam::usesButton(now, "pad:leftx"));
}

TEST_CASE("os dados de quem joga vão e voltam iguais") {
  const adam::PlayerData data{.fields = {{"best", 12.5},
                                         {"seen", true},
                                         {"at", adam::Vec3{1, 2, 3}},
                                         {"name", std::string("Maré \"alta\"")}},
                              .buttons = {{"jump", {"K", "pad:a"}}}};
  CHECK(must(adam::readPlayer("a", adam::writePlayer(data))) == data);
  CHECK(!adam::readPlayer("a", "{\"fields\": 3}"));
  CHECK(!adam::readPlayer("a", "{"));
}
