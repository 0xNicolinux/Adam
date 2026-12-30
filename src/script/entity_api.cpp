#include "script/entity_api.hpp"

#include <lua.h>
#include <lualib.h>

#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "estado/schema.hpp"
#include "estado/world.hpp"
#include "script/vm.hpp"

namespace adam {
namespace {

// A referência vai no próprio valor, sem memória reservada. Por isso == funciona, e a ordem
// dela em tabelas não depende de endereços, que mudam a cada execução.
constexpr int entityTag = 1;
static_assert(sizeof(void*) == sizeof(EntityId));

// luaL_error e parentes lançam exceção: nada depois deles é executado.
ScriptContext& context(lua_State* L) { return *static_cast<ScriptContext*>(Vm::owner(L)); }

EntityId entityAt(lua_State* L, int index) {
  if (lua_type(L, index) != LUA_TLIGHTUSERDATA) luaL_typeerror(L, index, "entity");
  return std::bit_cast<EntityId>(lua_tolightuserdatatagged(L, index, entityTag));
}

}  // namespace

void pushEntity(lua_State* L, EntityId id) {
  lua_pushlightuserdatatagged(L, std::bit_cast<void*>(id), entityTag);
}

EntityId aliveAt(lua_State* L, int index) {
  const EntityId id = entityAt(L, index);
  if (id == EntityId{}) luaL_error(L, "referência vazia: nenhum objeto foi guardado aqui");
  if (!context(L).world.alive(id)) luaL_error(L, "este objeto já foi destruído. Confira antes com :alive()");
  return id;
}

namespace {

std::uint32_t componentAt(lua_State* L, int index) {
  const char* name = luaL_checkstring(L, index);
  const auto component = context(L).world.schema().component(name);
  if (!component) luaL_error(L, "componente desconhecido: %s", name);
  return *component;
}

// O campo pedido no índice 2, já conferido contra o objeto.
std::uint32_t fieldOf(lua_State* L, EntityId id) {
  int atom = -1;
  const char* name = lua_tostringatom(L, 2, &atom);
  if (name == nullptr) luaL_error(L, "um objeto só tem campos com nome");
  if (atom < 0) luaL_error(L, "nenhum componente tem o campo %s", name);
  const World& world = context(L).world;
  const auto field = static_cast<std::uint32_t>(atom);
  const std::uint32_t component = world.schema().key(field).component;
  if (!world.has(id, component)) {
    luaL_error(L, "o campo %s é de %s, que este objeto não tem", name,
               world.schema().components()[component].c_str());
  }
  return field;
}

void pushField(lua_State* L, const World& world, EntityId id, std::uint32_t field) {
  switch (world.schema().key(field).type) {
    case FieldType::number:
      lua_pushnumber(L, world.read<double>(id, field));
      break;
    case FieldType::boolean:
      lua_pushboolean(L, world.read<bool>(id, field) ? 1 : 0);
      break;
    case FieldType::vector: {
      const auto v = world.read<Vec3>(id, field);
      lua_pushvector(L, v.x, v.y, v.z);
      break;
    }
    case FieldType::entity:
      pushEntity(L, world.read<EntityId>(id, field));
      break;
    case FieldType::text: {
      const std::string_view text = world.text(world.read<TextId>(id, field));
      lua_pushlstring(L, text.data(), text.size());
      break;
    }
  }
}

TextId textAt(lua_State* L, World& world, int index) {
  std::size_t size = 0;
  const char* text = lua_tolstring(L, index, &size);
  const auto id = world.text({text, size});
  if (!id)
    luaL_error(
        L, "textos demais no estado, em número ou em tamanho. Guarde números e monte o texto ao desenhar");
  return *id;
}

// Grava o valor do índice dado, que precisa ser do tipo do campo: 3 não vira "3".
void setField(lua_State* L, World& world, EntityId id, std::uint32_t field, int index) {
  const FieldType type = world.schema().key(field).type;
  const int given = lua_type(L, index);
  const auto reject = [&](const char* what) {
    luaL_error(L, "%s recebeu %s. Costuma vir de uma divisão por zero ou da raiz de um número negativo",
               world.schema().fields()[field].name.c_str(), what);
  };
  if (type == FieldType::number && given == LUA_TNUMBER) {
    const double value = lua_tonumber(L, index);
    if (std::isnan(value)) reject("um número que não existe (nan)");
    world.write(id, field, value);
  } else if (type == FieldType::boolean && given == LUA_TBOOLEAN) {
    world.write(id, field, lua_toboolean(L, index) != 0);
  } else if (type == FieldType::vector && given == LUA_TVECTOR) {
    const float* v = lua_tovector(L, index);
    if (!std::isfinite(v[0]) || !std::isfinite(v[1]) || !std::isfinite(v[2]))
      reject("um vetor que não existe (nan ou infinito)");
    world.write(id, field, Vec3{v[0], v[1], v[2]});
  } else if (type == FieldType::entity && given == LUA_TLIGHTUSERDATA) {
    world.write(id, field, entityAt(L, index));
  } else if (type == FieldType::text && given == LUA_TSTRING) {
    world.write(id, field, textAt(L, world, index));
  } else {
    luaL_error(L, "%s é %s; recebeu %s", world.schema().fields()[field].name.c_str(),
               std::string(typeName(type)).c_str(), luaL_typename(L, index));
  }
}

int entityIndex(lua_State* L) {
  const EntityId id = aliveAt(L, 1);
  pushField(L, context(L).world, id, fieldOf(L, id));
  return 1;
}

int entityNewIndex(lua_State* L) {
  const EntityId id = aliveAt(L, 1);
  setField(L, context(L).world, id, fieldOf(L, id), 3);
  return 0;
}

void rejectState(lua_State* L, const World& world, EntityId id) {
  if (world.state() == id) luaL_error(L, "o objeto state existe do começo ao fim da partida");
}

int entityMethod(lua_State* L) {
  const char* const method = lua_namecallatom(L, nullptr);
  const std::string_view name = method;
  World& world = context(L).world;
  if (name == "alive") {
    lua_pushboolean(L, world.alive(entityAt(L, 1)) ? 1 : 0);
    return 1;
  }
  const EntityId id = aliveAt(L, 1);
  if (name == "destroy") {
    rejectState(L, world, id);
    world.destroy(id);
    return 0;
  }
  if (name == "has") {
    lua_pushboolean(L, world.has(id, componentAt(L, 2)) ? 1 : 0);
    return 1;
  }
  if (name == "add") {
    const std::uint32_t component = componentAt(L, 2);
    if (world.has(id, component)) luaL_error(L, "o objeto já tem %s", lua_tostring(L, 2));
    world.add(id, component);
    return 0;
  }
  if (name == "remove") {
    rejectState(L, world, id);
    const std::uint32_t component = componentAt(L, 2);
    const auto& names = world.schema().components();
    for (std::uint32_t i = 0; i < names.size(); ++i) {
      if (i != component && world.has(id, i) && (world.schema().withNeeds(i) & World::bit(component)) != 0) {
        luaL_error(L, "%s precisa de %s. Remova %s antes", names[i].c_str(), names[component].c_str(),
                   names[i].c_str());
      }
    }
    world.remove(id, component);
    return 0;
  }
  luaL_error(L, "um objeto tem :alive, :destroy, :has, :add e :remove; não %s", method);
}

int entityText(lua_State* L) {
  const EntityId id = entityAt(L, 1);
  lua_pushfstring(L, "entity %d.%d", static_cast<int>(id.slot), static_cast<int>(id.generation));
  return 1;
}

// spawn("boat", "body", { hp = 3 }): os valores iniciais são opcionais e vêm por último.
int spawn(lua_State* L) {
  World& world = context(L).world;
  const int count = lua_gettop(L);
  const int values = count > 0 && lua_istable(L, count) ? count : 0;
  for (int i = 1; i <= count - (values > 0 ? 1 : 0); ++i) (void)componentAt(L, i);
  const auto id = world.spawn();
  if (!id) luaL_error(L, "objetos demais: o máximo é %d", static_cast<int>(World::maxEntities));
  for (int i = 1; i <= count - (values > 0 ? 1 : 0); ++i) {
    const std::uint32_t component = componentAt(L, i);
    if (!world.has(*id, component)) world.add(*id, component);
  }
  pushEntity(L, *id);
  if (values > 0) {
    const int entity = lua_gettop(L);
    for (int at = lua_rawiter(L, values, 0); at >= 0; at = lua_rawiter(L, values, at)) {
      lua_pushvalue(L, -2);
      lua_pushvalue(L, -2);
      lua_settable(L, entity);
      lua_pop(L, 2);
    }
  }
  return 1;
}

// each("boat", "body"): a lista dos objetos que têm todos. É uma cópia: pode criar e destruir no laço.
int each(lua_State* L) {
  ScriptContext& ctx = context(L);
  std::uint64_t mask = 0;
  luaL_checkstring(L, 1);
  for (int i = 1; i <= lua_gettop(L); ++i) mask |= World::bit(componentAt(L, i));
  ctx.world.each(mask, ctx.found);
  lua_createtable(L, static_cast<int>(ctx.found.size()), 0);
  for (std::size_t i = 0; i < ctx.found.size(); ++i) {
    pushEntity(L, ctx.found[i]);
    lua_rawseti(L, -2, static_cast<int>(i) + 1);
  }
  return 1;
}

// random() vai de 0 a 1; random(a, b) dá um inteiro de a até b.
int random(lua_State* L) {
  const double unit = context(L).world.random().unit();
  if (lua_gettop(L) == 0) {
    lua_pushnumber(L, unit);
    return 1;
  }
  const double low = luaL_checknumber(L, 1);
  const double high = luaL_checknumber(L, 2);
  if (!(low <= high) || std::floor(low) != low || std::floor(high) != high) {
    luaL_error(L, "random(a, b) pede dois inteiros, o menor primeiro");
  }
  lua_pushnumber(L, low + std::floor(unit * (high - low + 1)));
  return 1;
}

// hits(): lista de { first, second, at, impact }, dos objetos que passaram a se tocar no passo anterior.
int hits(lua_State* L) {
  const std::vector<Hit>& list = context(L).world.hits();
  lua_createtable(L, static_cast<int>(list.size()), 0);
  for (std::size_t i = 0; i < list.size(); ++i) {
    const Hit& hit = list[i];
    lua_createtable(L, 0, 4);
    pushEntity(L, hit.first);
    lua_setfield(L, -2, "first");
    pushEntity(L, hit.second);
    lua_setfield(L, -2, "second");
    lua_pushvector(L, hit.at.x, hit.at.y, hit.at.z);
    lua_setfield(L, -2, "at");
    lua_pushnumber(L, hit.impact);
    lua_setfield(L, -2, "impact");
    lua_rawseti(L, -2, static_cast<int>(i) + 1);
  }
  return 1;
}

int frame(lua_State* L) {
  lua_pushnumber(L, static_cast<double>(context(L).world.frame()));
  return 1;
}

std::int16_t fieldAtom(lua_State* L, const char* name, std::size_t size) {
  const auto field = context(L).world.schema().field({name, size});
  return field ? static_cast<std::int16_t>(*field) : std::int16_t{-1};
}

}  // namespace

void openEntityApi(lua_State* L, const World& world) {
  lua_callbacks(L)->useratom = fieldAtom;

  pushEntity(L, EntityId{});
  lua_createtable(L, 0, 5);
  const luaL_Reg methods[] = {{"__index", entityIndex},
                              {"__newindex", entityNewIndex},
                              {"__namecall", entityMethod},
                              {"__tostring", entityText}};
  for (const luaL_Reg& method : methods) {
    lua_pushcfunction(L, method.func, method.name);
    lua_setfield(L, -2, method.name);
  }
  lua_pushstring(L, "entity");
  lua_setfield(L, -2, "__type");
  lua_setreadonly(L, -1, 1);
  lua_setmetatable(L, -2);
  lua_setglobal(L, "entity");

  const luaL_Reg functions[] = {
      {"spawn", spawn}, {"each", each}, {"random", random}, {"frame", frame}, {"hits", hits}};
  for (const luaL_Reg& function : functions) {
    lua_pushcfunction(L, function.func, function.name);
    lua_setglobal(L, function.name);
  }
  pushEntity(L, world.state());
  lua_setglobal(L, Schema::stateName.data());
}

}  // namespace adam
