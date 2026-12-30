#include <lua.h>

#include <cmath>
#include <cstdint>
#include <expected>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/error.hpp"
#include "estado/moves.hpp"
#include "estado/sprite.hpp"
#include "script/fields.hpp"
#include "script/tables.hpp"
#include "script/vm.hpp"

namespace adam {
namespace {

// Um inteiro de 0 a 4095 no lugar index da lista no topo da pilha.
std::optional<std::uint32_t> placeAt(lua_State* L, int index) {
  lua_rawgeti(L, -1, index);
  const double value = lua_type(L, -1) == LUA_TNUMBER ? lua_tonumber(L, -1) : -1;
  lua_pop(L, 1);
  if (!(value >= 0 && value < 4096) || std::floor(value) != value) return std::nullopt;
  return static_cast<std::uint32_t>(value);
}

// { coluna, linha, count = 6, rate = 12 } ou { frames = { { 0, 0 }, { 3, 1 } }, rate = 12 }.
std::optional<SpriteClip> readSpriteClip(lua_State* L) {
  if (!lua_istable(L, -1)) return std::nullopt;
  SpriteClip out;
  Fields fields{L};
  float count = 1;
  fields.number("count", count);
  fields.number("rate", out.rate);
  bool good = true;
  fields.read("frames", LUA_TTABLE, [&] {
    for (int i = 1; i <= lua_objlen(L, -1); ++i) {
      lua_rawgeti(L, -1, i);
      const auto column = lua_istable(L, -1) ? placeAt(L, 1) : std::nullopt;
      const auto row = lua_istable(L, -1) ? placeAt(L, 2) : std::nullopt;
      lua_pop(L, 1);
      good = good && column && row;
      if (column && row) out.frames.push_back({.column = *column, .row = *row});
    }
  });
  if (!good || !fields.good || !(out.rate > 0 && out.rate <= 240)) return std::nullopt;
  if (!out.frames.empty()) return out;
  const auto column = placeAt(L, 1);
  const auto row = placeAt(L, 2);
  if (!column || !row || !(count >= 1 && count <= 1024) || std::floor(count) != count) return std::nullopt;
  for (std::uint32_t i = 0; i < static_cast<std::uint32_t>(count); ++i)
    out.frames.push_back({.column = *column + i, .row = *row});
  return out;
}

Result<Sprite> readSpriteBody(lua_State* L) {
  if (!lua_istable(L, -1)) return std::unexpected(Error{"o arquivo precisa terminar com return { ... }"});
  Sprite out;
  Fields fields{L};
  float side = 0;
  float width = 0;
  fields.text("image", out.image);
  fields.text("relief", out.relief);
  fields.number("cell", side);
  fields.number("cellWidth", width);
  fields.number("tall", out.tall);
  fields.number("foot", out.foot);
  fields.number("middle", out.middle);
  if (width == 0) width = side;
  const auto whole = [](float n) { return n >= 1 && n <= 4096 && std::floor(n) == n; };
  if (!fields.good || out.image.empty() || !whole(side) || !whole(width) ||
      !(out.tall > 0 && out.tall <= 1000)) {
    return std::unexpected(Error{
        "image e relief são textos; cell, a altura de cada quadro em pontos; cellWidth, a largura, se for "
        "outra; tall, a altura na cena em metros; foot e middle, em pontos"});
  }
  out.cellHeight = static_cast<std::uint32_t>(side);
  out.cellWidth = static_cast<std::uint32_t>(width);
  lua_rawgetfield(L, -1, "clips");
  if (!lua_istable(L, -1)) return std::unexpected(Error{"falta clips, os movimentos pelo nome"});
  for (int at = lua_rawiter(L, -1, 0); at >= 0; at = lua_rawiter(L, -1, at)) {
    const std::string name = lua_type(L, -2) == LUA_TSTRING ? lua_tostring(L, -2) : "";
    auto clip = readSpriteClip(L);
    if (name.empty() || !clip) {
      return std::unexpected(Error{
          std::format("clips.{}: é a coluna e a linha do primeiro quadro, quantos são em seguida e quantos "
                      "passam por segundo, como run = {{ 0, 1, count = 6, rate = 12 }}",
                      name)});
    }
    clip->name = name;
    out.clips.push_back(*std::move(clip));
    lua_pop(L, 2);
  }
  if (out.clips.empty()) return std::unexpected(Error{"clips está vazio"});
  return out;
}

std::optional<Deed> readDeed(lua_State* L) {
  Deed out;
  if (lua_type(L, -1) == LUA_TSTRING) {
    out.clip = lua_tostring(L, -1);
    return out;
  }
  if (!lua_istable(L, -1)) return std::nullopt;
  Fields fields{L};
  fields.text("clip", out.clip);
  fields.text("above", out.above);
  fields.flag("loops", out.loops);
  return fields.good && !out.clip.empty() ? std::optional(out) : std::nullopt;
}

// Os pedaços do corpo que cai, na tabela no topo da pilha.
Result<void> readLimbs(lua_State* L, std::vector<Limb>& out) {
  for (int i = 1; i <= lua_objlen(L, -1); ++i) {
    lua_rawgeti(L, -1, i);
    Limb limb;
    bool good = lua_istable(L, -1);
    if (good) {
      Fields own{L};
      own.text("bone", limb.bone);
      own.text("tip", limb.tip);
      own.vector("reach", limb.reach);
      own.number("radius", limb.radius);
      own.number("mass", limb.mass);
      own.number("swing", limb.swing);
      own.number("twist", limb.twist);
      own.vector("hinge", limb.hinge);
      own.number("least", limb.least);
      own.number("most", limb.most);
      own.number("firm", limb.firm);
      constexpr float turn = 3.14F;
      const auto within = [](float n, float low, float high) { return n >= low && n <= high; };
      good = own.good && !limb.bone.empty() && within(limb.radius, 0.001F, 100) &&
             within(limb.mass, 0.001F, 1e6F) && within(limb.swing, 0, turn) && within(limb.twist, 0, turn) &&
             within(limb.least, -turn, limb.most) && within(limb.most, limb.least, turn) &&
             within(limb.firm, 0, 1000);
    }
    lua_pop(L, 1);
    if (!good) {
      return std::unexpected(Error{std::format(
          "limbs[{}] é {{ bone = \"thigh\", tip = \"shin\", radius = 0.07, mass = 8, swing = 1, twist "
          "= 0.3 }}; em um joelho, hinge = vector.create(1, 0, 0), least = 0, most = 2.3",
          i)});
    }
    out.push_back(std::move(limb));
  }
  return {};
}

Result<Moves> readMovesBody(lua_State* L) {
  if (!lua_istable(L, -1)) return std::unexpected(Error{"o arquivo precisa terminar com return { ... }"});
  Moves out;
  Fields fields{L};
  fields.text("rise", out.rise);
  fields.text("fall", out.fall);
  fields.text("land", out.land);
  fields.number("blend", out.blend);
  fields.number("turning", out.turning);
  fields.number("rising", out.rising);
  if (!fields.good || !(out.blend >= 0 && out.blend <= 10) || !(out.turning >= 0 && out.turning <= 1000) ||
      !(out.rising >= 0 && out.rising <= 60)) {
    return std::unexpected(
        Error{"rise, fall e land são nomes de movimentos; blend e rising, segundos; turning, um número"});
  }
  lua_rawgetfield(L, -1, "ground");
  const int count = lua_istable(L, -1) ? lua_objlen(L, -1) : 0;
  for (int i = 1; i <= count; ++i) {
    lua_rawgeti(L, -1, i);
    GroundMove move;
    bool good = lua_istable(L, -1);
    if (good) {
      Fields own{L};
      own.text("clip", move.clip);
      own.number("speed", move.speed);
      good = own.good && !move.clip.empty();
    }
    // O primeiro pode ser parado; cada um dos outros é mais rápido que o anterior.
    if (good) good = out.ground.empty() ? move.speed >= 0 : move.speed > out.ground.back().speed;
    if (!good) {
      return std::unexpected(
          Error{std::format("ground[{}] é {{ clip = \"walk\", speed = 1.6 }}, do mais lento ao mais rápido, "
                            "em metros por segundo",
                            i)});
    }
    out.ground.push_back(std::move(move));
    lua_pop(L, 1);
  }
  lua_pop(L, 1);
  if (out.ground.empty())
    return std::unexpected(Error{"falta ground, a lista dos movimentos de quem está no chão"});
  lua_rawgetfield(L, -1, "limbs");
  if (lua_istable(L, -1)) {
    if (auto done = readLimbs(L, out.limbs); !done) return std::unexpected(std::move(done).error());
  }
  lua_pop(L, 1);
  lua_rawgetfield(L, -1, "plays");
  if (lua_isnil(L, -1)) return out;
  if (!lua_istable(L, -1)) return std::unexpected(Error{"plays é uma tabela de movimentos pelo nome"});
  for (int at = lua_rawiter(L, -1, 0); at >= 0; at = lua_rawiter(L, -1, at)) {
    const std::string name = lua_type(L, -2) == LUA_TSTRING ? lua_tostring(L, -2) : "";
    auto deed = readDeed(L);
    if (name.empty() || !deed) {
      return std::unexpected(Error{std::format(
          "plays.{} é o nome de um movimento ou {{ clip = \"slash\", above = \"spine\", loops = false }}",
          name)});
    }
    out.deeds.emplace(name, *std::move(deed));
    lua_pop(L, 2);
  }
  return out;
}

template <class T>
Result<T> readWith(const std::string& file, std::string_view source, Result<T> (*body)(lua_State*)) {
  Vm vm(nullptr);
  if (auto done = vm.run(file, source, 1); !done) return std::unexpected(std::move(done).error());
  auto out = body(vm.state());
  if (!out) return std::unexpected(Error{std::move(out).error().message, file});
  return out;
}

}  // namespace

Result<Sprite> readSprite(const std::string& file, std::string_view source) {
  return readWith(file, source, readSpriteBody);
}
Result<Moves> readMoves(const std::string& file, std::string_view source) {
  return readWith(file, source, readMovesBody);
}

}  // namespace adam
