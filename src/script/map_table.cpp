#include <lua.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/error.hpp"
#include "estado/block_map.hpp"
#include "script/fields.hpp"
#include "script/tables.hpp"
#include "script/vm.hpp"

namespace adam {
namespace {

constexpr std::array<std::pair<std::string_view, BlockShape>, 7> shapes = {{{"block", BlockShape::block},
                                                                            {"none", BlockShape::none},
                                                                            {"ledge", BlockShape::ledge},
                                                                            {"right", BlockShape::rampRight},
                                                                            {"left", BlockShape::rampLeft},
                                                                            {"far", BlockShape::rampFar},
                                                                            {"near", BlockShape::rampNear}}};

// { coluna, linha }, no topo da pilha.
std::optional<BlockTile> readTile(lua_State* L) {
  std::array<std::uint32_t, 2> out{};
  for (int i = 0; i < 2; ++i) {
    lua_rawgeti(L, -1, i + 1);
    const double value = lua_type(L, -1) == LUA_TNUMBER ? lua_tonumber(L, -1) : -1;
    lua_pop(L, 1);
    if (!(value >= 0 && value < 4096 && std::floor(value) == value)) return std::nullopt;
    out.at(static_cast<std::size_t>(i)) = static_cast<std::uint32_t>(value);
  }
  return BlockTile{.column = out[0], .row = out[1]};
}

std::optional<Block> readBlock(lua_State* L) {
  if (!lua_istable(L, -1)) return std::nullopt;
  const auto tile = readTile(L);
  if (!tile) return std::nullopt;
  Block out{.tile = *tile, .top = *tile, .side = *tile};
  Fields fields{L};
  for (const auto& [name, target] : {std::pair{"top", &out.top}, {"side", &out.side}}) {
    fields.read(name, LUA_TTABLE, [&] {
      const auto other = readTile(L);
      fields.good &= other.has_value();
      if (other) *target = *other;
    });
  }
  fields.flag("joins", out.joins);
  for (const char* const name : {"shape", "ramp"}) {
    std::string text;
    fields.text(name, text);
    if (text.empty()) continue;
    const auto shape = std::ranges::find(shapes, text, &std::pair<std::string_view, BlockShape>::first);
    const bool ramp = std::string_view(name) == "ramp";
    if (shape == shapes.end() || ramp != (shape->second >= BlockShape::rampRight)) return std::nullopt;
    out.shape = shape->second;
  }
  return fields.good ? std::optional(out) : std::nullopt;
}

// rows, a lista de linhas no topo da pilha.
bool readRows(lua_State* L, std::vector<std::string>& out) {
  if (!lua_istable(L, -1) || lua_objlen(L, -1) == 0) return false;
  for (int i = 1; i <= lua_objlen(L, -1); ++i) {
    lua_rawgeti(L, -1, i);
    if (lua_type(L, -1) != LUA_TSTRING) return false;
    out.emplace_back(lua_tostring(L, -1));
    lua_pop(L, 1);
  }
  return true;
}

Result<void> checkLetters(const BlockMap& map) {
  for (std::size_t layer = 0; layer < map.layers.size(); ++layer) {
    for (std::size_t row = 0; row < map.layers[layer].size(); ++row) {
      const std::string& line = map.layers[layer][row];
      for (std::size_t column = 0; column < line.size(); ++column) {
        const char letter = line[column];
        if (letter == ' ' || letter == '.' || map.blocks.contains(letter) || map.marks.contains(letter))
          continue;
        return std::unexpected(Error{std::format(
            "camada {}, linha {}, coluna {}: “{}” não está em key nem em marks. Vazio é ponto ou espaço",
            layer + 1, row + 1, column + 1, letter)});
      }
    }
  }
  return {};
}

Result<BlockMap> readTable(lua_State* L) {
  if (!lua_istable(L, -1)) return std::unexpected(Error{"o arquivo precisa terminar com return { ... }"});
  BlockMap map;
  Fields fields{L};
  auto cell = static_cast<float>(map.cell);
  fields.text("image", map.image);
  fields.text("relief", map.relief);
  fields.text("marks", map.marks);
  fields.number("cell", cell);
  fields.number("size", map.size);
  map.depth = map.size;
  fields.number("depth", map.depth);
  fields.flag("floor", map.floor);
  if (!fields.good || map.image.empty()) {
    return std::unexpected(
        Error{"image, relief e marks são textos; cell, size e depth, números; floor, true "
              "ou false. Só image é obrigatório"});
  }
  if (!(cell >= 1 && cell <= 4096 && std::floor(cell) == cell && map.size > 0 && map.size <= 1000 &&
        map.depth >= 0 && map.depth <= 1000) ||
      (map.floor && map.depth == 0)) {
    return std::unexpected(
        Error{"cell é um inteiro de 1 a 4096, e size e depth, até 1000 metros. Só um mapa "
              "sem floor aceita depth = 0"});
  }
  map.cell = static_cast<std::uint32_t>(cell);
  lua_rawgetfield(L, -1, "key");
  if (!lua_istable(L, -1)) return std::unexpected(Error{"falta key, o que cada letra é"});
  for (int at = lua_rawiter(L, -1, 0); at >= 0; at = lua_rawiter(L, -1, at)) {
    const std::string name = lua_type(L, -2) == LUA_TSTRING ? lua_tostring(L, -2) : "";
    const auto block = readBlock(L);
    if (name.size() != 1 || !block) {
      return std::unexpected(Error{std::format(
          "key[\"{}\"]: a chave é uma letra sem acento, e o valor, a coluna e a linha na imagem, como "
          "{{ 0, 1, shape = \"none\" }}. shape é block, none ou ledge; ramp é right, left, far ou near",
          name)});
    }
    map.blocks[name[0]] = *block;
    lua_pop(L, 2);
  }
  lua_pop(L, 1);
  lua_rawgetfield(L, -1, "layers");
  const auto wrong = [] {
    return std::unexpected(Error{"falta rows, a lista das linhas, ou layers, uma lista delas por camada"});
  };
  if (lua_istable(L, -1)) {
    for (int i = 1; i <= lua_objlen(L, -1); ++i) {
      lua_rawgeti(L, -1, i);
      if (!readRows(L, map.layers.emplace_back())) return wrong();
      lua_pop(L, 1);
    }
    if (map.layers.empty()) return wrong();
  } else {
    lua_pop(L, 1);
    lua_rawgetfield(L, -1, "rows");
    if (!readRows(L, map.layers.emplace_back())) return wrong();
  }
  if (auto done = checkLetters(map); !done) return std::unexpected(done.error());
  return map;
}

}  // namespace

Result<BlockMap> readBlockMap(const std::string& file, std::string_view source) {
  Vm vm(nullptr);
  if (auto done = vm.run(file, source, 1); !done) return std::unexpected(std::move(done).error());
  auto map = readTable(vm.state());
  if (!map) return std::unexpected(Error{std::move(map).error().message, file});
  return map;
}

}  // namespace adam
