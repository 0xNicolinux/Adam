#version 450
#define VERT
#include "comum.glsl"
layout(location = 0) out vec3 rel;
layout(location = 1) out vec4 now;
layout(location = 2) out vec4 old;
layout(location = 3) out vec2 flat_;
layout(std140, set = 1, binding = 1) uniform Pass { vec4 part; } P;
#include "ondas.glsl"
void main() {
  // Grade em leque diante da câmera: fina perto, larga no horizonte.
  int q = gl_VertexIndex % 6, cell = gl_VertexIndex / 6;
  int cx = cell % 220, cy = cell / 220;
  ivec2 o = ivec2(q == 1 || q == 2 || q == 4 ? 1 : 0, q == 2 || q == 4 || q == 5 ? 1 : 0);
  float d = 3.0 * pow(1600.0, float(cy + o.y) / 180.0);
  float s = (float(cx + o.x) / 220.0 * 2.0 - 1.0) * d * 1.25 / F.right.w;
  vec2 p = F.eye.xz + F.ahead.xz * d + F.right.xz * s;
  flat_ = p;
  vec3 w = vec3(p.x, F.water.x, p.y) + swell(p, F.eye.w, d);
  rel = w - F.eye.xyz;
  vec3 back = vec3(p.x, F.water.x, p.y) + swell(p, F.eye.w - 1.0 / 60.0, d) - F.eye.xyz;
  now = F.vpNow * vec4(rel, 1);
  old = F.vpOld * vec4(back, 1);
  gl_Position = F.vp * vec4(rel, 1);
}
