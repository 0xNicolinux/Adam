#include <lua.h>
#include <lualib.h>

#include <array>
#include <cstddef>
#include <string_view>
#include <utility>
#include <vector>

#include "estado/schema.hpp"
#include "estado/world.hpp"
#include "script/entity_api.hpp"
#include "script/vm.hpp"

namespace adam {
namespace {

constexpr std::size_t maxCues = 64;

void readOption(lua_State* L, Cue& cue) {
  const std::string_view name = lua_type(L, -2) == LUA_TSTRING ? lua_tostring(L, -2) : "";
  const std::array<std::pair<std::string_view, double*>, 5> numbers = {{{"loudness", &cue.loudness},
                                                                        {"pitch", &cue.pitch},
                                                                        {"muffle", &cue.muffle},
                                                                        {"echo", &cue.echo},
                                                                        {"earshot", &cue.earshot}}};
  for (const auto& [known, target] : numbers) {
    if (name != known) continue;
    if (lua_type(L, -1) != LUA_TNUMBER) luaL_error(L, "%s é um número", lua_tostring(L, -2));
    *target = lua_tonumber(L, -1);
    return;
  }
  if (name == "channel" && lua_type(L, -1) == LUA_TSTRING) {
    cue.channel = lua_tostring(L, -1);
  } else if (const float* v = lua_tovector(L, -1); name == "at" && v != nullptr) {
    cue.at = Vec3{v[0], v[1], v[2]};
  } else {
    luaL_error(L, "play aceita loudness, pitch, muffle, echo, earshot, channel (texto) e at (vector)");
  }
}

// play("splash.wav", { loudness = 0.5 }): um som solto, que toca até o fim sozinho.
int play(lua_State* L) {
  std::vector<Cue>& cues = static_cast<ScriptContext*>(Vm::owner(L))->world.cues();
  Cue cue{.audio = luaL_checkstring(L, 1)};
  if (!lua_isnoneornil(L, 2)) {
    luaL_checktype(L, 2, LUA_TTABLE);
    for (int at = lua_rawiter(L, 2, 0); at >= 0; at = lua_rawiter(L, 2, at)) {
      readOption(L, cue);
      lua_pop(L, 2);
    }
  }
  if (cues.size() == maxCues) luaL_error(L, "sons demais no mesmo passo: o máximo é 64");
  cues.push_back(std::move(cue));
  return 0;
}

}  // namespace

void openSoundApi(lua_State* L) {
  lua_pushcfunction(L, play, "play");
  lua_setglobal(L, "play");
}

}  // namespace adam
