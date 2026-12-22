#include "box2d.hpp"
#include <box2d/box2d.h>
#include <cmath>
#include <vector>

namespace adam {
// Rebuild the small world from the serialized state so a restore has no
// hidden solver history. Coordinates in the public API are pixels.
void stepBoxes(J &entities) {
  constexpr float ppm = 64;
  struct World {
    b2WorldId id;
    ~World() { b2DestroyWorld(id); }
  };
  auto def = b2DefaultWorldDef();
  def.gravity = {0, 9.81f};
  World world{b2CreateWorld(&def)};
  std::vector<std::pair<J *, b2BodyId>> moving;
  unsigned count = 0;
  for (auto &e : entities) {
    if (!e.isMember("physics"))
      continue;
    check(++count <= 256, "too many physics bodies");
    auto kind = e["physics"].asString();
    check(kind == "static" || kind == "dynamic", "unknown physics mode");
    float hx = e["w"].asFloat() / 2, hy = e["h"].asFloat() / 2;
    float x = e["x"].asFloat(), y = e["y"].asFloat();
    check(hx >= .5f && hy >= .5f && hx <= 3200 && hy <= 3200 &&
              std::abs(x) <= 320000 && std::abs(y) <= 320000,
          "Box2D geometry out of bounds");
    auto body = b2DefaultBodyDef();
    body.position = {(x + hx) / ppm, (y + hy) / ppm};
    body.fixedRotation = true;
    if (kind == "dynamic") {
      body.type = b2_dynamicBody;
      auto &v = e["body"];
      float vx = v.get("vx", 0).asFloat(), vy = v.get("vy", 0).asFloat();
      check(std::abs(vx) <= 20000 && std::abs(vy) <= 20000,
            "Box2D velocity out of bounds");
      body.linearVelocity = {vx / ppm, vy / ppm};
    }
    auto id = b2CreateBody(world.id, &body);
    auto shape = b2MakeBox(hx / ppm, hy / ppm);
    auto config = b2DefaultShapeDef();
    b2CreatePolygonShape(id, &config, &shape);
    if (kind == "dynamic")
      moving.emplace_back(&e, id);
  }
  b2World_Step(world.id, 1.f / 60, 4);
  for (auto [ptr, id] : moving) {
    auto &e = *ptr;
    auto p = b2Body_GetPosition(id), v = b2Body_GetLinearVelocity(id);
    e["x"] = p.x * ppm - e["w"].asFloat() / 2;
    e["y"] = p.y * ppm - e["h"].asFloat() / 2;
    e["body"]["vx"] = v.x * ppm;
    e["body"]["vy"] = v.y * ppm;
  }
}
} // namespace adam
