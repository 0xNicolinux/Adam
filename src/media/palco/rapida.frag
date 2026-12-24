#version 450
#include "comum.glsl"
// Suavização rápida, no método do FXAA de qualidade: acha a borda, anda nos dois sentidos até o fim dela e desloca a
// leitura conforme a distância. Bordas quase retas, com degraus compridos, também se desfazem.
layout(set = 2, binding = 0) uniform sampler2D colorMap;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
vec3 look(vec2 q) { return textureLod(colorMap, q, 0.0).rgb; }
float tone(vec2 q) { return sqrt(lum(look(q))); }
void main() {
  vec2 px = F.size.zw;
  vec3 c = look(uv);
  float m = sqrt(lum(c)), n = tone(uv + vec2(0, -px.y)), s = tone(uv + vec2(0, px.y)), w = tone(uv + vec2(-px.x, 0)), e = tone(uv + vec2(px.x, 0));
  float lo = min(m, min(min(n, s), min(w, e))), hi = max(m, max(max(n, s), max(w, e))), range = hi - lo;
  if (range < max(0.02, hi * 0.09)) { color = vec4(c, 1); return; }
  float nw = tone(uv - px), ne = tone(uv + vec2(px.x, -px.y)), sw = tone(uv + vec2(-px.x, px.y)), se = tone(uv + px);
  float across = abs(nw + sw - 2.0 * w) + 2.0 * abs(n + s - 2.0 * m) + abs(ne + se - 2.0 * e);
  float along = abs(nw + ne - 2.0 * n) + 2.0 * abs(w + e - 2.0 * m) + abs(sw + se - 2.0 * s);
  bool flat_ = across >= along; // borda deitada
  float a = flat_ ? n : w, b = flat_ ? s : e, ga = abs(a - m), gb = abs(b - m);
  float side = ga >= gb ? -1.0 : 1.0, mean = 0.5 * (m + (ga >= gb ? a : b)), limit = max(ga, gb) * 0.25;
  vec2 up = flat_ ? vec2(0, px.y) : vec2(px.x, 0), go = flat_ ? vec2(px.x, 0) : vec2(0, px.y);
  vec2 start = uv + up * side * 0.5;
  const float hop[12] = float[](1.0, 1.0, 1.0, 1.0, 1.5, 2.0, 2.0, 2.0, 2.0, 4.0, 8.0, 8.0);
  float reach[2], last[2];
  for (int k = 0; k < 2; ++k) {
    vec2 dir = go * (k == 0 ? -1.0 : 1.0);
    float far = 0.0, d = 0.0;
    for (int i = 0; i < 12; ++i) {
      far += hop[i];
      d = tone(start + dir * far) - mean;
      if (abs(d) >= limit) break;
    }
    reach[k] = far, last[k] = d;
  }
  float near = min(reach[0], reach[1]), end = reach[0] < reach[1] ? last[0] : last[1];
  float shift = (end < 0.0) != (m - mean < 0.0) ? 0.5 - near / (reach[0] + reach[1]) : 0.0;
  // Ponto isolado, menor que um pixel: mistura com a vizinhança.
  float around = (2.0 * (n + s + w + e) + nw + ne + sw + se) / 12.0;
  float dot_ = smoothstep(0.0, 1.0, sat(abs(around - m) / range));
  color = vec4(look(uv + up * side * max(shift, dot_ * dot_ * 0.6)), 1);
}
