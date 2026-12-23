#include "physics.hpp"
#include "script.hpp"
#include <box2d/box2d.h>
#include <cmath>
#include <numbers>
#include <vector>

namespace adam {
namespace {
constexpr float pixels = 64; // por metro
constexpr float degrees = 180 / std::numbers::pi_v<float>;
constexpr int bodyLimit = 512;

struct World {
  b2WorldId id;
  ~World() { b2DestroyWorld(id); }
};
struct Body {
  b2BodyId id;
  bool moving;
  float w, h;
};
// Campo numérico da tabela no índice dado, com padrão e limite.
float number(lua_State *l, int table, const char *key, double other, double limit) {
  lua_getfield(l, table, key);
  if (!lua_isnil(l, -1) && !lua_isnumber(l, -1))
    fail(std::string("física: ") + key + " precisa ser um número");
  const double v = lua_isnil(l, -1) ? other : lua_tonumber(l, -1);
  lua_pop(l, 1);
  if (!std::isfinite(v) || std::abs(v) > limit)
    fail(std::string("física: ") + key + " fora do limite");
  return float(v);
}
std::string word(lua_State *l, int table, const char *key, const char *other) {
  lua_getfield(l, table, key);
  const char *text = lua_isnil(l, -1) ? other : lua_tostring(l, -1);
  check(text, std::string("física: ") + key + " precisa ser texto");
  std::string out = text;
  lua_pop(l, 1);
  return out;
}
void set(lua_State *l, int table, const char *key, double v) {
  lua_pushnumber(l, v);
  lua_setfield(l, table, key);
}
// Lê a entidade no topo da pilha e cria o corpo. Devolve sem corpo se não houver physics.
bool build(lua_State *l, b2WorldId world, int index, Body &out) {
  const int e = lua_gettop(l);
  const int kind = lua_getfield(l, e, "physics");
  if (kind == LUA_TNIL)
    return false;
  std::string type, shape = "box";
  float friction = .6f, bounce = 0, density = 1;
  bool fixed = false;
  if (kind == LUA_TSTRING)
    type = lua_tostring(l, -1);
  else {
    check(kind == LUA_TTABLE, "física: physics é um texto ou uma tabela");
    const int p = lua_gettop(l);
    type = word(l, p, "type", "dynamic");
    shape = word(l, p, "shape", "box");
    friction = number(l, p, "friction", .6, 100);
    bounce = number(l, p, "bounce", 0, 1);
    density = number(l, p, "density", 1, 1e4);
    lua_getfield(l, p, "fixed");
    fixed = lua_toboolean(l, -1);
  }
  check(friction >= 0 && bounce >= 0 && density > 0,
        "física: friction e bounce não podem ser negativos, e density é maior que zero");
  auto body = b2DefaultBodyDef();
  if (type == "dynamic")
    body.type = b2_dynamicBody;
  else if (type == "kinematic")
    body.type = b2_kinematicBody;
  else
    check(type == "static", "física: tipo desconhecido: " + type +
                                " (use dynamic, static ou kinematic)");
  out.moving = body.type != b2_staticBody;
  out.w = number(l, e, "w", 0, 1e5);
  out.h = number(l, e, "h", 0, 1e5);
  check(out.w >= 1 && out.h >= 1, "física: w e h precisam ter pelo menos 1 pixel");
  body.position = {(number(l, e, "x", 0, 1e6) + out.w / 2) / pixels,
                   (number(l, e, "y", 0, 1e6) + out.h / 2) / pixels};
  body.rotation = b2MakeRot(std::remainder(number(l, e, "angle", 0, 1e9), 360.f) / degrees);
  body.motionLocks.angularZ = fixed;
  if (out.moving && lua_getfield(l, e, "body") == LUA_TTABLE) {
    const int v = lua_gettop(l);
    body.linearVelocity = {number(l, v, "vx", 0, 2e4) / pixels,
                           number(l, v, "vy", 0, 2e4) / pixels};
    body.angularVelocity = number(l, v, "spin", 0, 2e4) / degrees;
  }
  out.id = b2CreateBody(world, &body);
  auto def = b2DefaultShapeDef();
  def.userData = reinterpret_cast<void *>(std::intptr_t(index));
  def.density = density;
  def.material.friction = friction;
  def.material.restitution = bounce;
  if (shape == "circle") {
    const b2Circle circle{{0, 0}, std::min(out.w, out.h) / 2 / pixels};
    b2CreateCircleShape(out.id, &def, &circle);
  } else {
    check(shape == "box", "física: forma desconhecida: " + shape + " (use box ou circle)");
    const auto box = b2MakeBox(out.w / 2 / pixels, out.h / 2 / pixels);
    b2CreatePolygonShape(out.id, &def, &box);
  }
  return true;
}
int touching(b2ShapeId shape) {
  return int(reinterpret_cast<std::intptr_t>(b2Shape_GetUserData(shape)));
}
} // namespace

int physics(lua_State *l) {
  luaL_checktype(l, 1, LUA_TTABLE);
  const float gravity = float(luaL_optnumber(l, 2, 980));
  lua_getfield(l, 1, "entities");
  luaL_checktype(l, -1, LUA_TTABLE);
  const int list = lua_gettop(l), count = int(lua_rawlen(l, list));
  auto def = b2DefaultWorldDef();
  def.gravity = {0, gravity / pixels};
  const World world{b2CreateWorld(&def)};
  std::vector<std::pair<int, Body>> bodies;
  for (int i = 1; i <= count; ++i) {
    lua_rawgeti(l, list, i);
    Body body{};
    if (lua_istable(l, -1) && build(l, world.id, i, body))
      bodies.emplace_back(i, body);
    lua_settop(l, list);
    check(int(bodies.size()) <= bodyLimit, "física: mais de 512 corpos");
  }
  b2World_Step(world.id, 1.f / 60, 8);
  std::vector<b2ContactData> contacts;
  for (const auto &[index, body] : bodies) {
    if (!body.moving)
      continue;
    lua_rawgeti(l, list, index);
    const int e = lua_gettop(l);
    const auto at = b2Body_GetPosition(body.id);
    const auto velocity = b2Body_GetLinearVelocity(body.id);
    set(l, e, "x", double(at.x) * pixels - body.w / 2);
    set(l, e, "y", double(at.y) * pixels - body.h / 2);
    set(l, e, "angle", double(b2Rot_GetAngle(b2Body_GetRotation(body.id))) * degrees);
    if (lua_getfield(l, e, "body") != LUA_TTABLE) {
      lua_newtable(l);
      lua_pushvalue(l, -1);
      lua_setfield(l, e, "body");
    }
    const int v = lua_gettop(l);
    set(l, v, "vx", double(velocity.x) * pixels);
    set(l, v, "vy", double(velocity.y) * pixels);
    set(l, v, "spin", double(b2Body_GetAngularVelocity(body.id)) * degrees);
    // e.contacts: ids encostados neste passo, na ordem de s.entities.
    contacts.resize(size_t(b2Body_GetContactCapacity(body.id)));
    contacts.resize(size_t(
        b2Body_GetContactData(body.id, contacts.data(), int(contacts.size()))));
    std::vector<int> others;
    for (const auto &contact : contacts) {
      const int a = touching(contact.shapeIdA), b = touching(contact.shapeIdB);
      if (contact.manifold.pointCount > 0)
        others.push_back(a == index ? b : a);
    }
    std::sort(others.begin(), others.end());
    if (others.empty())
      lua_pushnil(l);
    else {
      lua_newtable(l);
      int n = 0;
      for (int other : others) {
        lua_rawgeti(l, list, other);
        lua_getfield(l, -1, "id");
        lua_rawseti(l, -3, ++n);
        lua_pop(l, 1);
      }
    }
    lua_setfield(l, e, "contacts");
    lua_settop(l, list);
  }
  return 0;
}
} // namespace adam
