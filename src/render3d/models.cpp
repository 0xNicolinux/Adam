#include "commands.hpp"
#include "texture.hpp"
#include <algorithm>
#include <cmath>

namespace adam::three::gfx {
// model(nome, x,y,z [, escala, giro, tintura]) lê assets/nome.glb
int model(lua_State *l) {
  auto &a = store(l);
  auto name = plain(l, 1, ".glb");
  auto p = vec(l, 2);
  float scale = luaL_optnumber(l, 5, 1), yaw = luaL_optnumber(l, 6, 0);
  auto color = luaL_optinteger(l, 7, 0xffffff);
  auto it = a.models.find(name);
  if (it == a.models.end())
    it = a.models.try_emplace(name, a.root / "assets" / name).first;
  glPushMatrix();
  glTranslatef(p.x, p.y, p.z);
  glRotatef(yaw, 0, 1, 0);
  glScalef(scale, scale, scale);
  float angle = glm::radians(yaw);
  V local(sun.x * cosf(angle) - sun.z * sinf(angle), sun.y,
          sun.x * sinf(angle) + sun.z * cosf(angle));
  V mul(((color >> 16) & 255) / 255.f, ((color >> 8) & 255) / 255.f,
        (color & 255) / 255.f);
  auto &lighting = a.lighting;
  for (auto &part : it->second.parts) {
    auto texture = a.textures.get(part);
    if (!part.png.empty() && !texture)
      return luaL_error(l, "model texture must be PNG or JPG: %s", name.c_str());
    lighting.textured(texture != 0);
    drawPart(part, texture, [&](const models::Vertex &v) {
      if (lighting.active)
        return glm::min(V(part.color) * mul, V(1));
      float light = .55f + .5f * std::max(0.f, glm::dot(local, v.normal));
      return glm::min(V(part.color) * mul * light, V(1));
    });
  }
  lighting.textured(false);
  glPopMatrix();
  return 0;
}
} // namespace adam::three::gfx
