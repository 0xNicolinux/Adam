#version 450
#include "comum.glsl"
// Suavização rápida, na ideia do FXAA: acha a direção da borda pelo brilho dos cantos e mistura ao longo dela.
layout(set = 2, binding = 0) uniform sampler2D colorMap;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
vec3 look(vec2 q) { return textureLod(colorMap, q, 0.0).rgb; }
float tone(vec3 c) { return sqrt(lum(c)); }
void main() {
  vec2 px = F.size.zw;
  vec3 c = look(uv);
  float m = tone(c), a = tone(look(uv + px * vec2(-1, -1))), b = tone(look(uv + px * vec2(1, -1))),
        d = tone(look(uv + px * vec2(-1, 1))), e = tone(look(uv + px * vec2(1, 1)));
  float lo = min(m, min(min(a, b), min(d, e))), hi = max(m, max(max(a, b), max(d, e)));
  if (hi - lo < max(0.03, hi * 0.11)) { color = vec4(c, 1); return; }
  vec2 dir = vec2(d + e - a - b, a + d - b - e);
  float soft = max((a + b + d + e) * 0.03, 0.008);
  dir = clamp(dir / (min(abs(dir.x), abs(dir.y)) + soft), vec2(-8), vec2(8)) * px;
  vec3 near = 0.5 * (look(uv - dir / 6.0) + look(uv + dir / 6.0));
  vec3 far = near * 0.5 + 0.25 * (look(uv - dir * 0.5) + look(uv + dir * 0.5));
  float l = tone(far);
  color = vec4(l < lo || l > hi ? near : far, 1);
}
