#pragma once
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "base/error.hpp"
#include "estado/block_map.hpp"
#include "estado/moves.hpp"
#include "estado/sprite.hpp"
#include "estado/terrain.hpp"
#include "estado/texts.hpp"
#include "estado/wave.hpp"

namespace adam {

// Lê wave.luau, que devolve o corte da onda em cada idade, do mar aberto até a praia:
//   return { { vector.create(distância, altura, espuma), ... }, ... }
Result<WaveShape> readWaveShape(const std::string& file, std::string_view source);

// Os botões de uma ação. Teclas têm os nomes do SDL, como "Space"; botões do controle e do mouse levam o
// aparelho antes: "pad:a", "pad:dpleft", "pad:lefttrigger", "pad:leftx-" (metade de um eixo), "mouse:left".
struct Control {
  std::vector<std::string> press;              // de uma ação que só está apertada ou não
  std::vector<std::string> minus, plus, axis;  // de uma que dá um número de -1 a 1
  bool number = false;
};
using Controls = std::map<std::string, Control, std::less<>>;
// Lê controls.luau:
//   return { jump = { "Space", "pad:a" }, steer = { minus = { "Left" }, plus = { "Right" }, axis = {
//   "pad:leftx" } } }
Result<Controls> readControls(const std::string& file, std::string_view source);

// Lê texts/<língua>.luau, que devolve os textos por chave:
//   return { ["menu.play"] = "Jogar", waves = { one = "{n} onda", other = "{n} ondas" } }
Result<Texts> readTexts(const std::string& language, const std::string& file, std::string_view source);

// Lê um mapa de blocos, escrito com letras:
//   return { image = "tiles.png", cell = 16, marks = "o",
//     key = { ["#"] = { 0, 0, joins = true }, ["/"] = { 4, 0, ramp = "right" }, ["="] = { 5, 0, shape =
//     "ledge" } }, rows = { "..o..", "../##", "#####" } }
// Um ponto ou um espaço é vazio. Os campos estão em estado/block_map.hpp.
Result<BlockMap> readBlockMap(const std::string& file, std::string_view source);

// Lê um terreno. A segunda textura cobre a primeira onde o chão passa de 30 graus, por inteiro a partir de
// 45:
//   return { heights = "hills.png", size = vector.create(256, 40, 256), layers = {
//     { image = "grass.png", relief = "grass_n.png", scale = 3 },
//     { image = "rock.png", scale = 5, slope = { 30, 45 } } } }
// Os campos estão em estado/terrain.hpp e em Ground, de estado/model.hpp.
Result<Terrain> readTerrain(const std::string& file, std::string_view source);

// Lê os movimentos de um sprite, cada um a partir de uma coluna e uma linha da imagem:
//   return { image = "hero.png", cell = 32, tall = 1.8, clips = { run = { 0, 1, count = 6, rate = 12 } } }
// Os campos estão em estado/sprite.hpp.
Result<Sprite> readSprite(const std::string& file, std::string_view source);

// Lê que movimento um personagem faz em cada situação. Serve a um sprite e a um .glb:
//   return { ground = { { clip = "idle" }, { clip = "walk", speed = 1.6 } }, rise = "jump", fall = "fall",
//     plays = { attack = { clip = "slash", above = "spine" } } }
// Os campos estão em estado/moves.hpp.
Result<Moves> readMoves(const std::string& file, std::string_view source);

}  // namespace adam
