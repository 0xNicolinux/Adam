#version 450
#include "comum.glsl"
layout(set = 2, binding = 0) uniform sampler2D motionMap;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec2 v;
void main() { // o maior movimento de cada ladrilho
  v = vec2(0);
  float best = 0.0;
  vec2 tile = 1.0 / vec2(textureSize(motionMap, 0)) * 20.0;
  for (int y = 0; y < 6; ++y) for (int x = 0; x < 6; ++x) {
    vec2 m = texture(motionMap, uv + (vec2(x, y) / 5.0 - 0.5) * tile).rg;
    float l = dot(m * F.size.xy, m * F.size.xy);
    if (l > best) { best = l; v = m; }
  }
}
