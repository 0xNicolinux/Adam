#include <lua.h>
#include <lualib.h>

#include <cstdint>
#include <expected>
#include <format>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "base/error.hpp"
#include "estado/schema.hpp"
#include "estado/world.hpp"
#include "script/entity_api.hpp"
#include "script/vm.hpp"

namespace adam {
namespace {

constexpr double stepTime = 1.0 / 60;

ScriptContext& context(lua_State* L) { return *static_cast<ScriptContext*>(Vm::owner(L)); }

std::uint32_t fieldOf(const World& world, std::string_view name) {
  const auto field = world.schema().field(name);
  if (!field) throw std::logic_error("faltam os componentes da engine");
  return *field;
}
std::uint32_t timers(const World& world) {
  const auto component = world.schema().component("timer");
  if (!component) throw std::logic_error("faltam os componentes da engine");
  return *component;
}

// Põe a função calls[name] no topo da pilha. Falso se ela não existe, com a pilha como estava.
bool pushCall(lua_State* L, int calls, const char* name) {
  if (calls == LUA_NOREF) return false;
  lua_getref(L, calls);
  lua_rawgetfield(L, -1, name);
  lua_remove(L, -2);
  if (lua_isfunction(L, -1)) return true;
  lua_pop(L, 1);
  return false;
}

// after(2, "explode", bomb?) e every(2, "explode", bomb?): chamam calls.explode(bomb) daqui a dois segundos.
// Devolvem o objeto do temporizador; destruí-lo cancela.
int startTimer(lua_State* L, bool repeats) {
  ScriptContext& ctx = context(L);
  const double seconds = luaL_checknumber(L, 1);
  const char* const name = luaL_checkstring(L, 2);
  if (!(seconds >= 0 && seconds <= 1e7)) luaL_error(L, "o tempo é em segundos, a partir de zero");
  if (repeats && seconds < stepTime) luaL_error(L, "every pede ao menos um passo, 1/60 de segundo");
  if (!pushCall(L, ctx.calls, name)) {
    luaL_error(L,
               "não há a função %s em calls. Faça return { step = ..., calls = { %s = function() ... end } }",
               name, name);
  }
  lua_pop(L, 1);
  World& world = ctx.world;
  const EntityId on = lua_isnoneornil(L, 3) ? EntityId{} : aliveAt(L, 3);
  const auto text = world.text(name);
  const auto id = text ? world.spawn() : std::nullopt;
  if (!id) luaL_error(L, "objetos ou textos demais no mundo");
  world.add(*id, timers(world));
  world.write(*id, fieldOf(world, "timerCalls"), *text);
  world.write(*id, fieldOf(world, "timerLeft"), seconds);
  world.write(*id, fieldOf(world, "timerEvery"), repeats ? seconds : 0.0);
  world.write(*id, fieldOf(world, "timerOn"), on);
  pushEntity(L, *id);
  return 1;
}
int after(lua_State* L) { return startTimer(L, false); }
int every(lua_State* L) { return startTimer(L, true); }

}  // namespace

void openTimerApi(lua_State* L) {
  lua_pushcfunction(L, after, "after");
  lua_setglobal(L, "after");
  lua_pushcfunction(L, every, "every");
  lua_setglobal(L, "every");
}

Result<void> stepTimers(ScriptContext& ctx) {
  World& world = ctx.world;
  lua_State* L = ctx.vm->state();
  std::vector<EntityId> list;
  world.each(World::bit(timers(world)), list);
  const std::uint32_t leftField = fieldOf(world, "timerLeft");
  for (const EntityId id : list) {
    if (world.leaving(id)) continue;  // cancelado por um dos anteriores
    const auto on = world.read<EntityId>(id, fieldOf(world, "timerOn"));
    const bool bound = on != EntityId{};
    if (bound && (!world.alive(on) || world.leaving(on))) {
      world.destroy(id);
      continue;
    }
    const double left = world.read<double>(id, leftField) - stepTime;
    if (left > stepTime / 2) {
      world.write(id, leftField, left);
      continue;
    }
    const auto again = world.read<double>(id, fieldOf(world, "timerEvery"));
    if (again > 0) {
      world.write(id, leftField, left + again);
    } else {
      world.destroy(id);
    }
    const std::string name(world.text(world.read<TextId>(id, fieldOf(world, "timerCalls"))));
    if (!pushCall(L, ctx.calls, name.c_str())) {
      return std::unexpected(Error{std::format("um temporizador chama {}, que não está em calls", name)});
    }
    if (bound) pushEntity(L, on);
    if (auto done = ctx.vm->call(bound ? 1 : 0, 0); !done) return done;
  }
  return {};
}

}  // namespace adam
