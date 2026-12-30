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
#include "estado/model.hpp"
#include "estado/schema.hpp"
#include "estado/terrain.hpp"
#include "script/fields.hpp"
#include "script/tables.hpp"
#include "script/vm.hpp"

namespace adam {
namespace {

constexpr std::string_view layerHelp =
    "é { image = \"grass.png\", relief = \"grass_n.png\", scale = 4, gloss = 0, slope = { 30, 45 }, "
    "above = { 20, 25 }, paint = 1 }. Só image é obrigatório";

// Os números de uma lista no topo da pilha, se forem exatamente estes tantos.
template <std::size_t count>
std::optional<std::array<float, count>> readList(lua_State* L) {
  if (!lua_istable(L, -1) || lua_objlen(L, -1) != static_cast<int>(count)) return std::nullopt;
  std::array<float, count> out{};
  for (std::size_t i = 0; i < count; ++i) {
    lua_rawgeti(L, -1, static_cast<int>(i) + 1);
    const bool good = lua_type(L, -1) == LUA_TNUMBER && std::isfinite(lua_tonumber(L, -1));
    if (good) out.at(i) = static_cast<float>(lua_tonumber(L, -1));
    lua_pop(L, 1);
    if (!good) return std::nullopt;
  }
  return out;
}

bool readPaints(lua_State* L, std::array<std::string, maxGroundPaints>& out) {
  const int count = lua_objlen(L, -1);
  if (count < 1 || count > static_cast<int>(out.size())) return false;
  for (int i = 1; i <= count; ++i) {
    lua_rawgeti(L, -1, i);
    const bool good = lua_type(L, -1) == LUA_TSTRING;
    if (good) out.at(static_cast<std::size_t>(i) - 1) = lua_tostring(L, -1);
    lua_pop(L, 1);
    if (!good) return false;
  }
  return true;
}

std::optional<GroundLayer> readLayer(lua_State* L) {
  if (!lua_istable(L, -1)) return std::nullopt;
  GroundLayer out;
  Fields fields{L};
  fields.text("image", out.image);
  fields.text("relief", out.relief);
  fields.number("scale", out.scale);
  fields.number("gloss", out.gloss);
  for (const auto& [name, target] : {std::pair{"slope", &out.slope}, {"above", &out.above}}) {
    fields.read(name, LUA_TTABLE, [&] {
      const auto range = readList<2>(L);
      fields.good &= range && (*range)[0] < (*range)[1];
      if (range) *target = Span{.from = (*range)[0], .to = (*range)[1]};
    });
  }
  float paint = 0;
  fields.number("paint", paint);
  out.paint = static_cast<std::uint32_t>(std::clamp(paint, 0.0F, 3.0F * maxGroundPaints));
  const bool good = fields.good && !out.image.empty() && out.scale > 0 && std::isfinite(out.scale) &&
                    out.gloss >= 0 && out.gloss <= 1 && static_cast<float>(out.paint) == paint;
  return good ? std::optional(out) : std::nullopt;
}

// Uma caverna é uma linha de pontos: { v(8, 3, 9), v(20, 2, 9), radius = 3 }.
bool readCave(lua_State* L, std::vector<Bore>& out) {
  if (!lua_istable(L, -1)) return false;
  Fields fields{L};
  float radius = 2.5F;
  fields.number("radius", radius);
  const int count = lua_objlen(L, -1);
  if (!fields.good || count < 1 || !(radius >= leastBore && radius <= mostBore)) return false;
  std::optional<Vec3> before;
  for (int i = 1; i <= count; ++i) {
    lua_rawgeti(L, -1, i);
    const float* const v = lua_tovector(L, -1);
    const bool good = v != nullptr && std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]);
    const Vec3 at = good ? Vec3{v[0], v[1], v[2]} : Vec3{};
    lua_pop(L, 1);
    if (!good) return false;
    if (before || count == 1) out.push_back({.from = before.value_or(at), .to = at, .radius = radius});
    before = at;
  }
  return true;
}

Result<Terrain> readTable(lua_State* L) {
  if (!lua_istable(L, -1)) return std::unexpected(Error{"o arquivo precisa terminar com return { ... }"});
  Terrain out;
  Fields fields{L};
  fields.text("heights", out.heights);
  // Uma imagem só, ou uma lista delas.
  lua_rawgetfield(L, -1, "paint");
  const bool several = lua_istable(L, -1);
  lua_pop(L, 1);
  if (several) {
    fields.read("paint", LUA_TTABLE, [&] { fields.good &= readPaints(L, out.ground.paints); });
  } else {
    fields.text("paint", out.ground.paints[0]);
  }
  fields.read("size", LUA_TVECTOR, [&] {
    const float* const v = lua_tovector(L, -1);
    out.size = {v[0], v[1], v[2]};
  });
  const auto fits = [](float metres) { return metres > 0 && metres <= 100'000; };
  if (!fields.good || out.heights.empty() || !fits(out.size.x) || !fits(out.size.y) || !fits(out.size.z)) {
    return std::unexpected(
        Error{"heights é a imagem das alturas, e size, um vector com a largura, a altura e o comprimento em "
              "metros"});
  }
  fields.read("cut", LUA_TTABLE, [&] {
    const auto list = readList<4>(L);
    fields.good = list.has_value();
    if (!list) return;
    for (const float n : *list) fields.good &= n >= 0 && n <= 65536 && std::floor(n) == n;
    if (!fields.good) return;
    const auto whole = [&](std::size_t i) { return static_cast<std::uint32_t>(list->at(i)); };
    out.cut = TerrainCut{.column = whole(0), .row = whole(1), .columns = whole(2), .rows = whole(3)};
  });
  if (!fields.good) {
    return std::unexpected(Error{
        "cut são quatro inteiros: a coluna e a linha onde o corte começa, e quantos quadrados ele tem"});
  }
  fields.read("caves", LUA_TTABLE, [&] {
    for (int i = 1; fields.good && i <= lua_objlen(L, -1); ++i) {
      lua_rawgeti(L, -1, i);
      fields.good = readCave(L, out.caves);
      lua_pop(L, 1);
    }
  });
  if (!fields.good || out.caves.size() > 4096) {
    return std::unexpected(
        Error{"caves é uma lista de cavernas, cada uma com os pontos por onde passa, contados do canto do "
              "terreno, e o raio: { vector.create(8, 3, 9), vector.create(20, 2, 9), radius = 3 }"});
  }
  lua_rawgetfield(L, -1, "layers");
  const int count = lua_istable(L, -1) ? lua_objlen(L, -1) : 0;
  if (count < 1 || count > static_cast<int>(maxGroundLayers)) {
    return std::unexpected(
        Error{std::format("layers é uma lista de 1 a {} texturas, da de baixo à de cima", maxGroundLayers)});
  }
  out.ground.layers.reserve(static_cast<std::size_t>(count));
  for (int i = 1; i <= count; ++i) {
    lua_rawgeti(L, -1, i);
    const auto layer = readLayer(L);
    if (!layer) return std::unexpected(Error{std::format("layers[{}] {}", i, layerHelp)});
    if (layer->paint != 0 && out.ground.paints.at((layer->paint - 1) / 3).empty())
      return std::unexpected(
          Error{std::format("layers[{}] usa paint, mas falta a imagem: 1 a 3 são as cores da primeira de "
                            "paint, e 4 a 6, da segunda",
                            i)});
    out.ground.layers.push_back(*layer);
    lua_pop(L, 1);
  }
  return out;
}

}  // namespace

Result<Terrain> readTerrain(const std::string& file, std::string_view source) {
  Vm vm(nullptr);
  if (auto done = vm.run(file, source, 1); !done) return std::unexpected(std::move(done).error());
  auto terrain = readTable(vm.state());
  if (!terrain) return std::unexpected(Error{std::move(terrain).error().message, file});
  return terrain;
}

}  // namespace adam
