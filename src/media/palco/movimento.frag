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
  // Sem sorteio aqui: com ele, pixels vizinhos usam velocidades diferentes e a borda vira xadrez.
  for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) {
    vec2 m = texture(tileMap, uv + vec2(x, y) * tp).rg;
    float l = length(m * F.size.xy);
    if (l > best) { best = l; v = m; }
  }
  v *= P.p.x; best *= P.p.x;
  if (best > P.p.y) { v *= P.p.y / best; best = P.p.y; }
  if (best < 0.7) { color = vec4(unsquash(here), 1); return; }
  // A borda suavizada pertence a quem está na frente; sem isso sobra um fio de um pixel em volta.
  float d = 1e9;
  vec2 at = uv;
  for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) {
    vec2 q = uv + vec2(x, y) / vec2(textureSize(depthMap, 0));
    float n = textureLod(depthMap, q, 0.0).r;
    if (n < d) { d = n; at = q; }
  }
  float own = length(textureLod(motionMap, at, 0.0).rg * F.size.xy) * P.p.x;
  float w = 1.0, r = ign(gl_FragCoord.xy) - 0.5;
  vec3 s = here;
  int n = int(clamp(best * 0.9, 8.0, 36.0)); // uma amostra por pixel, ou a borda vira xadrez
  for (int i = 0; i < n; ++i) { // McGuire: quem está na frente e corre cobre; quem está parado não borra
    float t = (float(i) + 0.5 + r) / float(n) - 0.5;
    vec2 q = uv + v * t;
    if (any(lessThan(q, vec2(0))) || any(greaterThan(q, vec2(1)))) continue;
    float dq = textureLod(depthMap, q, 0.0).r, sq = length(textureLod(motionMap, q, 0.0).rg * F.size.xy) * P.p.x, l = abs(t) * best;
    // Na mesma profundidade vale a velocidade do próprio pixel: o fundo não borra por cima do fogo, que não grava profundidade.
    float front = sat((d - dq) / (0.03 * d)), behind = sat(1.0 - (d - dq) / (0.05 * d));
    float k = front * smoothstep(l * 0.9, l * 1.1 + 1.0, sq + 0.5) + behind * smoothstep(l * 0.9, l * 1.1 + 1.0, own + 0.5);
    s += mix(here, textureLod(colorMap, q, 0.0).rgb, sat(k)); w += 1.0; // o que não cobre vale o próprio pixel: a borda se desfaz
  }
  color = vec4(unsquash(s / w), 1);
}
