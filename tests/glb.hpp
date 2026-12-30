#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

// Um braço de três ossos, dobrado no cotovelo, com um triângulo, um movimento e um fio.
inline std::string armGlb() {
  std::string bytes;
  const auto add = [&bytes](const auto& list) {
    bytes.append(reinterpret_cast<const char*>(list.data()), list.size() * sizeof(list[0]));
  };
  add(std::vector<float>{0, 0, 0, 1, 1, 0, 0, 2, 0});                  // 0: posições
  add(std::vector<float>{0, 0, 1, 0, 0, 1, 0, 0, 1});                  // 36: direções
  add(std::vector<std::uint16_t>{0, 1, 2, 0});                         // 72: triângulo, e dois bytes de sobra
  add(std::vector<std::uint8_t>{0, 0, 0, 0, 1, 0, 0, 0, 2, 3, 0, 0});  // 80: ossos de cada vértice
  add(std::vector<float>{1, 0, 0, 0, 1, 0, 0, 0, 1, 1, 0, 0});         // 92: pesos, sem somar 1 de propósito
  for (const float down : {0.0F, 1.0F, 1.8F, 0.0F}) {                  // 140: do modelo para cada osso
    const float side = down > 1.5F ? -0.6F : 0;
    add(std::vector<float>{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, side, -down, 0, 1});
  }
  add(std::vector<float>{0, 1});                                        // 396: tempos
  add(std::vector<float>{0, 0, 0, 1, 0, 0, 0.70710678F, 0.70710678F});  // 404: um quarto de volta em z
  const auto view = [](int at, int size) {
    return R"({"buffer":0,"byteOffset":)" + std::to_string(at) + R"(,"byteLength":)" + std::to_string(size) +
           "}";
  };
  const auto column = [](int view, int kind, int count, const char* type) {
    return R"({"bufferView":)" + std::to_string(view) + R"(,"componentType":)" + std::to_string(kind) +
           R"(,"count":)" + std::to_string(count) + R"(,"type":")" + type + "\"}";
  };
  std::string text = R"({"asset":{"version":"2.0"},
"extras":{"capsules":[{"joint":"ombro","a":[0,0,0],"b":[0,1,0],"radius":0.1}],
"strands":[{"beads":[["cotovelo",-1],["mao",3,1,0.5]],"calm":2,"air":1,"fall":1,"radius":0.02,"hits":[0]}],
"ties":[["cotovelo","mao"]]},"nodes":[
{"name":"ombro","children":[1,3]},
{"name":"cotovelo","children":[2],"translation":[0,1,0]},
{"name":"mao","translation":[0.6,0.8,0],"extras":{"planted":true}},
{"name":"meio","extras":{"helper":{"from":"ombro","to":"cotovelo","swing":0.5,"twist":0.5}}},
{"mesh":0,"skin":0}],
"skins":[{"joints":[0,1,2,3],"inverseBindMatrices":5}],
"meshes":[{"primitives":[{"attributes":{"POSITION":0,"NORMAL":1,"JOINTS_0":3,"WEIGHTS_0":4},"indices":2,"material":0}]}],
"materials":[{"pbrMetallicRoughness":{"baseColorFactor":[1,0.5,0.25,1],"roughnessFactor":0.4},"extras":{"soft":0.5}}],
"animations":[{"name":"gira","samplers":[{"input":6,"output":7}],
"channels":[{"sampler":0,"target":{"node":1,"path":"rotation"}}]}],
"buffers":[{"byteLength":436}],"bufferViews":[)" +
                     view(0, 36) + "," + view(36, 36) + "," + view(72, 6) + "," + view(80, 12) + "," +
                     view(92, 48) + "," + view(140, 256) + "," + view(396, 8) + "," + view(404, 32) +
                     R"(],"accessors":[)" + column(0, 5126, 3, "VEC3") + "," + column(1, 5126, 3, "VEC3") +
                     "," + column(2, 5123, 3, "SCALAR") + "," + column(3, 5121, 3, "VEC4") + "," +
                     column(4, 5126, 3, "VEC4") + "," + column(5, 5126, 4, "MAT4") + "," +
                     column(6, 5126, 2, "SCALAR") + "," + column(7, 5126, 2, "VEC4") + "]}";
  text.append((4 - (text.size() % 4)) % 4, ' ');
  std::string file;
  const auto number = [&file](std::size_t value) {
    const auto word = static_cast<std::uint32_t>(value);
    file.append(reinterpret_cast<const char*>(&word), sizeof(word));
  };
  number(0x46546C67);
  number(2);
  number(28 + text.size() + bytes.size());
  number(text.size());
  number(0x4E4F534A);
  file += text;
  number(bytes.size());
  number(0x004E4942);
  return file + bytes;
}
