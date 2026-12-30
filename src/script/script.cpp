#include "script/script.hpp"

#include <lua.h>

#include <expected>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

#include "base/error.hpp"
#include "script/entity_api.hpp"
#include "script/vm.hpp"

namespace adam {
namespace {

class LuauScript final : public Script {
 public:
  explicit LuauScript(Surroundings around)
      : context_{.world = around.world,
                 .probe = around.probe,
                 .stage = around.stage,
                 .carver = around.carver,
                 .wave = around.wave,
                 .found = {},
                 .vm = nullptr,
                 .read = std::move(around.read)},
        vm_(&context_) {
    context_.vm = &vm_;
  }

  Result<void> load(const std::string& file, std::string_view source) {
    lua_State* L = vm_.state();
    openEntityApi(L, context_.world);
    openPhysicsApi(L);
    openSceneApi(L);
    openCarveApi(L);
    openWaveApi(L);
    openSoundApi(L);
    openTimerApi(L);
    openModuleApi(L);
    if (auto done = vm_.run(file, source, 1); !done) return done;
    if (!lua_istable(L, -1))
      return std::unexpected(Error{"o arquivo precisa terminar com return { step = ... }", file});
    start_ = function("start");
    step_ = function("step");
    context_.calls = kept("calls", LUA_TTABLE);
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
    if (auto done = stepTimers(context_); !done) return done;
    lua_State* L = vm_.state();
    lua_getref(L, step_);
    lua_createtable(L, 0, static_cast<int>(input.size()));
    for (const auto& [name, value] : input) {
      if (const bool* pressed = std::get_if<bool>(&value)) {
        lua_pushboolean(L, *pressed ? 1 : 0);
      } else if (const double* number = std::get_if<double>(&value)) {
        lua_pushnumber(L, *number);
      } else {
        const auto& text = std::get<std::string>(value);
        lua_pushlstring(L, text.data(), text.size());
      }
      lua_setfield(L, -2, name.c_str());
    }
    return vm_.call(1, 0);
  }

 private:
  int function(const char* name) { return kept(name, LUA_TFUNCTION); }
  // Guarda o que tem esse nome, na tabela no topo da pilha.
  int kept(const char* name, int type) {
    lua_State* L = vm_.state();
    lua_rawgetfield(L, -1, name);
    const int ref = lua_type(L, -1) == type ? lua_ref(L, -1) : LUA_NOREF;
    lua_pop(L, 1);
    return ref;
  }

  ScriptContext context_;
  Vm vm_;
  int start_ = LUA_NOREF;
  int step_ = LUA_NOREF;
};

}  // namespace

Result<std::unique_ptr<Script>> Script::open(Surroundings around, const std::string& file,
                                             std::string_view source) {
  auto script = std::make_unique<LuauScript>(std::move(around));
  if (auto done = script->load(file, source); !done) return std::unexpected(std::move(done).error());
  return script;
}

}  // namespace adam
