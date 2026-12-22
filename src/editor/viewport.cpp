#include "viewport.hpp"
#include "json_vec.hpp"
#include <SDL3/SDL_opengl.h>
#include <algorithm>
#include <cstdio>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

namespace adam::editor {
using three::Display;
using three::drawPart;
using three::V;

void SceneViewport::render(SceneDocument &doc, Display &d, bool ui) {
  auto &scene = doc.scene;
  auto &nodes = doc.nodes();
  auto selected = doc.selected;
  auto camera = vector3(scene["camera"]);
  d.clear();
  d.rect(0, 0, 960, 540, 0x9ddbd8);
  d.camera(camera, glm::radians(scene["yaw"].asFloat()),
           glm::radians(scene["pitch"].asFloat()));
  glDisable(GL_FOG);
  d.cube({0, -.27, 0}, {150, .3, 150}, 0x429ca6, false);
  d.cube({0, -.10, 2}, {14, .2, 12}, 0xf5c984, false);
  if (ui)
    for (int n = -6; n <= 6; n++) {
      d.line({n, .01, -4}, {n, .01, 8}, 0xd9aa6c);
      d.line({-7, .01, n + 2}, {7, .01, n + 2}, 0xd9aa6c);
    }
  auto sun = glm::normalize(vector3(scene["light"]));
  if(sun.y>.08){
    glColor3ub(184,139,91);
    glBegin(GL_TRIANGLES);
    for(unsigned n=0;n<nodes.size();n++){
      auto transform=doc.matrix(n);
      for(auto&part:doc.model(n).parts)for(auto&v:part.vertices){
         auto p=V(transform*glm::vec4(v.position,1));
         p-=sun*(p.y/sun.y);
         glVertex3f(p.x,.004f,p.z);
      }
    }
    glEnd();
  }
  for (unsigned n = 0; n < nodes.size(); n++) {
    auto &mesh = doc.model(n);
    auto transform = doc.matrix(n);
    glPushMatrix();
    glMultMatrixf(glm::value_ptr(transform));
    for (auto &part : mesh.parts) {
      auto t = textures.get(part);
      check(part.png.empty() || t, "expected PNG base color");
      drawPart(part, t, [&](const models::Vertex &v) {
        float lighting =
            .52f + .48f * std::max(0.f, glm::dot(sun, glm::normalize(
                                                          glm::mat3(transform) *
                                                          v.normal)));
        return V(part.color) * lighting;
      });
    }
    if (ui && selected == n && outlines) {
      glDisable(GL_DEPTH_TEST);
      for (int axis = 0; axis < 3; axis++)
        for (int mask = 0; mask < 4; mask++) {
          V a = mesh.low;
          for (int k = 0; k < 2; k++)
            if (mask & (1 << k)) {
              int j = (axis + 1 + k) % 3;
              a[j] = mesh.high[j];
            }
          V b = a;
          b[axis] = mesh.high[axis];
          d.line(a, b, 0xfffb87);
        }
      glEnable(GL_DEPTH_TEST);
    }
    glPopMatrix();
  }
  d.overlay();
  if (!ui)
    return;
  d.rect(16, 15, 238, 35, 0x142835);
  d.text(28, 25, 2, "ADAM STUDIO", 0x66efd7);
  auto &node = nodes[selected];
  d.rect(16, 55, 238, 22 * std::min(12u, nodes.size()) + 14, 0x142835);
  int start = selected > 11 ? selected - 11 : 0;
  for (unsigned i = start; i < std::min(nodes.size(), start + 12u); i++)
    d.text(28, 65 + (i - start) * 22, 2,
           nodes[i]["id"].asString().substr(0, 13),
           i == selected ? 0xffed81 : 0xe8fbfa);
  char buf[160];
  auto p = vector3(node["position"]);
  std::snprintf(buf, sizeof buf, "XYZ %.2f %.2f %.2f   YAW %.0f   SCALE %.2f", p.x,
           p.y, p.z, node.get("yaw", 0).asFloat(),
           node.get("scale", 1).asFloat());
  d.rect(0, 474, 960, 66, 0x142835);
  d.text(22, 483, 2, buf, 0xffffff);
  d.text(22, 511, 2, "TAB Select / Arrows Move / Z Undo / F5 Save / F12 Shot",
         0x66efd7);
}
} // namespace adam::editor
