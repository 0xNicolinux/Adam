#include "script/script.hpp"

#include <lua.h>

#include <expected>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

#include "base/error.hpp"
#include "estado/wave.hpp"
#include "estado/world.hpp"
#include "script/entity_api.hpp"
#include "script/vm.hpp"

namespace adam {
namespace {

class LuauScript final : public Script {
 public:
  LuauScript(World& world, const WaveShape* wave)
      : context_{.world = world, .wave = wave, .found = {}}, vm_(&context_) {}

  Result<void> load(const std::string& file, std::string_view source) {
    lua_State* L = vm_.state();
    openEntityApi(L, context_.world);
    openWaveApi(L);
    if (auto done = vm_.run(file, source, 1); !done) return done;
    if (!lua_istable(L, -1))
      return std::unexpected(Error{"o arquivo precisa terminar com return { step = ... }", file});
    start_ = function("start");
    step_ = function("step");
    lua_pop(L, 1);
    if (step_ == LUA_NOREF)
      return std::unexpected(Error{"falta step, uma função, na tabela devolvida", file});
    return {};
  }

  Result<void> start() override {
    if (start_ == LUA_NOREF) return {};
    lua_getref(vm_.state(), start_);
    return vm_.call(0, 0);
  }

  Result<void> step(const Input& input) override {
    lua_State* L = vm_.state();
    lua_getref(L, step_);
    lua_createtable(L, 0, static_cast<int>(input.size()));
    for (const auto& [name, value] : input) {
      if (const bool* pressed = std::get_if<bool>(&value)) {
        lua_pushboolean(L, *pressed ? 1 : 0);
      } else {
        lua_pushnumber(L, std::get<double>(value));
      }
      lua_setfield(L, -2, name.c_str());
    }
    return vm_.call(1, 0);
  }

 private:
  // Guarda a função com esse nome, da tabela no topo da pilha.
  int function(const char* name) {
    lua_State* L = vm_.state();
    lua_rawgetfield(L, -1, name);
    const int ref = lua_isfunction(L, -1) ? lua_ref(L, -1) : LUA_NOREF;
    lua_pop(L, 1);
    return ref;
  }

  ScriptContext context_;
  Vm vm_;
  int start_ = LUA_NOREF;
  int step_ = LUA_NOREF;
};

}  // namespace

Result<std::unique_ptr<Script>> Script::open(World& world, const WaveShape* wave, const std::string& file,
                                             std::string_view source) {
  auto script = std::make_unique<LuauScript>(world, wave);
  if (auto done = script->load(file, source); !done) return std::unexpected(std::move(done).error());
  return script;
}

}  // namespace adam
