#version 450
#define VERT
#include "comum.glsl"
layout(location = 0) in vec3 at;
layout(location = 1) in vec4 normal; // w: luz do ambiente, de −1 (fresta) a 1 (clara); 0 no chão comum
layout(location = 2) in vec4 w0;
layout(location = 3) in vec4 w1;
layout(std140, set = 1, binding = 1) uniform Pass { vec4 part; } P;
layout(location = 0) out vec3 rel;
layout(location = 1) out vec3 nor;
layout(location = 2) out vec4 wa;
layout(location = 3) out vec4 wb;
layout(location = 4) out vec4 now;
layout(location = 5) out vec4 old;
layout(location = 6) out float fill;
invariant gl_Position;
void main() {
  rel = at - F.eye.xyz;
  nor = normal.xyz; fill = normal.w; wa = w0; wb = w1;
  now = F.vpNow * vec4(rel, 1);
  old = F.vpOld * vec4(rel, 1);
  gl_Position = P.part.y > 1.5 ? F.sunFar * vec4(rel, 1) : P.part.y > 0.5 ? F.sunNear * vec4(rel, 1) : F.vp * vec4(rel, 1);
}
