#version 450
#include "comum.glsl"
layout(set = 2, binding = 0) uniform sampler2D colorMap;
layout(set = 2, binding = 1) uniform sampler2D motionMap;
layout(set = 2, binding = 2) uniform sampler2D tileMap;
layout(set = 2, binding = 3) uniform sampler2D depthMap;
layout(std140, set = 3, binding = 1) uniform Pass { vec4 p; } P; // obturador, limite em pixels
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
vec3 unsquash(vec3 c) { return c / max(1.0 - max(c.r, max(c.g, c.b)), 1e-3); }
void main() {
  vec3 here = texture(colorMap, uv).rgb;
  vec2 v = vec2(0);
  float best = 0.0;
  vec2 tp = 1.0 / vec2(textureSize(tileMap, 0));
  vec2 j = (vec2(ign(gl_FragCoord.xy), ign(gl_FragCoord.yx + 17.0)) - 0.5) * 0.6;
  for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) {
    vec2 m = texture(tileMap, uv + (vec2(x, y) + j) * tp).rg;
    float l = length(m * F.size.xy);
    if (l > best) { best = l; v = m; }
  }
  v *= P.p.x; best *= P.p.x;
  if (best > P.p.y) { v *= P.p.y / best; best = P.p.y; }
  if (best < 0.7) { color = vec4(unsquash(here), 1); return; }
  float d = texture(depthMap, uv).r, own = length(texture(motionMap, uv).rg * F.size.xy) * P.p.x;
  float w = 1.0, r = ign(gl_FragCoord.xy) - 0.5;
  vec3 s = here;
  for (int i = 0; i < 12; ++i) { // McGuire: quem está na frente e corre cobre; quem está parado não borra
    float t = (float(i) + 0.5 + r) / 12.0 - 0.5;
    vec2 q = uv + v * t;
    if (any(lessThan(q, vec2(0))) || any(greaterThan(q, vec2(1)))) continue;
    float dq = texture(depthMap, q).r, sq = length(texture(motionMap, q).rg * F.size.xy) * P.p.x, l = abs(t) * best;
    float front = sat(1.0 - (dq - d) / (0.05 * d)), behind = sat(1.0 - (d - dq) / (0.05 * d));
    float k = front * smoothstep(l * 0.9, l * 1.1 + 1.0, sq + 0.5) + behind * smoothstep(l * 0.9, l * 1.1 + 1.0, own + 0.5);
    s += texture(colorMap, q).rgb * k; w += k;
  }
  color = vec4(unsquash(s / w), 1);
}
