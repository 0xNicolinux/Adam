#include "app/mentions.hpp"

#include <doctest.h>

#include <string>
#include <vector>

#include "base/error.hpp"

TEST_CASE("o que as regras citam é achado pelo texto") {
  const std::string rules = R"(
    local boats = require("boats") -- play("mudo.wav")
    --[[ model = "velho.glb" ]]
    local SKIN = { image = "skin.png", relief = "skin_n.png", finish = "skin_f.png" }
    spawn("body", { shape = "hull", solid = "rock.glb", at = v(0, 1, 0) })
    spawn("look", { model = 'cave.map.luau', shader = "moss.slang" }) scenes.open("isle.scene.luau")
    play("splash.wav") play("splash.wav")
  )";
  std::vector<std::string> asked;
  const auto read = [&](const std::string& name) -> adam::Result<std::string> {
    asked.push_back(name);
    return R"(local again = require("boats") return { hull = { model = "boat.glb", solid = "boat.glb" } })";
  };
  // O jogo entregue não leva o texto, só o que ele cita.
  std::string source = rules;
  SUBCASE("no texto") {}
  SUBCASE("nas citações que vão com o arquivo compilado") { source = adam::citationsOf(rules); }
  const adam::Mentions found = adam::mentionsOf(source, read);
  CHECK(asked == std::vector<std::string>{"boats.luau"});
  CHECK(found.needs.models == std::vector<std::string>{"boat.glb", "cave.map.luau"});
  CHECK(found.needs.images == std::vector<std::string>{"skin.png"});
  CHECK(found.needs.reliefs == std::vector<std::string>{"skin_n.png"});
  CHECK(found.needs.finishes == std::vector<std::string>{"skin_f.png"});
  CHECK(found.needs.scenes == std::vector<std::string>{"isle.scene.luau"});
  CHECK(found.needs.shaders == std::vector<std::string>{"moss.slang"});
  CHECK(found.sounds == std::vector<std::string>{"splash.wav"});
  REQUIRE(found.needs.solids.size() == 2);
  CHECK_FALSE(found.needs.solids[0].hull);
  CHECK(found.needs.solids[1].solid == "rock.glb");
  CHECK(found.needs.solids[1].hull);
}

TEST_CASE("as imagens das telas são adiantadas à parte") {
  const adam::Mentions found = adam::mentionsOf(
      R"(return { "sky.png", panel = "ui/*.png" })",
      [](const std::string&) -> adam::Result<std::string> { return ""; },
      [](const std::string&) { return std::vector<std::string>{"ui/map.png", "ui/letter.png"}; });
  CHECK(found.screens == std::vector<std::string>{"ui/map.png", "ui/letter.png"});
  CHECK(found.needs.images == std::vector<std::string>{"sky.png"});
}

TEST_CASE("as citações não levam as falas, e o casco vale mesmo depois de uma tabela no meio") {
  const std::string note = adam::citationsOf(
      R"(say("O tesouro fica na ilha.") spawn("b", { solid = "a.glb", look = { image = "b.png" }, shape = "hull" }))");
  CHECK_FALSE(note.contains("tesouro"));
  const adam::Mentions found =
      adam::mentionsOf(note, [](const std::string&) -> adam::Result<std::string> { return ""; });
  REQUIRE(found.needs.solids.size() == 1);
  CHECK(found.needs.solids[0].hull);
  CHECK(found.needs.images == std::vector<std::string>{"b.png"});
}
