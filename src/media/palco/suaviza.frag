#version 450
#include "comum.glsl"
layout(set = 2, binding = 0) uniform sampler2D aoMap;
layout(set = 2, binding = 1) uniform sampler2D depthMap;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec2 o;
void main() {
  ivec2 p = ivec2(gl_FragCoord.xy), top = ivec2(F.size.xy) - 1;
  float d = texelFetch(depthMap, p, 0).r, w = 0.0;
  vec2 s = vec2(0);
  for (int y = -2; y <= 1; ++y) for (int x = -2; x <= 1; ++x) {
    ivec2 q = clamp(p + ivec2(x, y), ivec2(0), top);
    float k = exp(-abs(texelFetch(depthMap, q, 0).r - d) / (0.02 * d + 0.05)) + 1e-4;
    s += texelFetch(aoMap, q, 0).rg * k; w += k;
  }
  o = s / w;
}
