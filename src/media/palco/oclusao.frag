#version 450
#include "comum.glsl"
layout(set = 2, binding = 0) uniform sampler2D depthMap;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec2 o; // oclusão do céu, sombra de contato do sol
vec3 at(vec2 q) { return fromScreen(q, texture(depthMap, q).r); }
void main() {
  float d = texture(depthMap, uv).r;
  if (d > 900.0) { o = vec2(1); return; }
  vec3 p = fromScreen(uv, d), v = -normalize(p);
  vec2 px = F.size.zw;
  vec3 dx1 = at(uv + vec2(px.x, 0)) - p, dx0 = p - at(uv - vec2(px.x, 0));
  vec3 dy1 = at(uv + vec2(0, px.y)) - p, dy0 = p - at(uv - vec2(0, px.y));
  vec3 n = normalize(cross(dot(dy1, dy1) < dot(dy0, dy0) ? dy1 : dy0, dot(dx1, dx1) < dot(dx0, dx0) ? dx1 : dx0));
  float r1 = ign(gl_FragCoord.xy), r2 = fract(r1 * 7.13 + 0.37);
  // Oclusão pelo horizonte (GTAO), com o raio em unidades do mundo.
  float radius = 2.4, occ = 0.0;
  vec2 span = vec2(F.right.w * 0.5, F.ahead.w * 0.5) * radius / d;
  span *= min(1.0, 0.12 / max(span.y, 1e-4));
  for (int s = 0; s < 3; ++s) {
    float a = (float(s) + r1) * PI / 3.0;
    vec2 dir = vec2(cos(a), sin(a));
    for (int side = -1; side <= 1; side += 2) {
      float h = 0.0;
      for (int i = 0; i < 5; ++i) {
        float t = (float(i) + r2) / 5.0;
        vec3 q = at(uv + dir * float(side) * span * t * t + dir * float(side) * px * 1.5) - p;
        float l = length(q);
        h = max(h, (dot(q / max(l, 1e-4), n) - 0.08) * sat(1.0 - l * l / (radius * radius * 1.6)));
      }
      occ += h;
    }
  }
  o.r = sat(1.0 - occ / 6.0 * 1.5);
  // Contato: anda até o sol na profundidade; o mapa de sombra não alcança frestas.
  float len = clamp(d * 0.05, 1.2, 9.0), lit = 1.0;
  bool near = false;
  if (F.sun.y > 0.0) {
    for (int i = 0; i < 14; ++i) {
      float t = (float(i) + 0.4 + r2 * 0.8) / 14.0;
      vec3 q = p + n * 0.03 + F.sun.xyz * len * t * t;
      vec4 c = F.vpNow * vec4(q, 1);
      vec2 s = vec2(c.x / c.w * 0.5 + 0.5, 0.5 - c.y / c.w * 0.5);
      if (any(lessThan(s, vec2(0))) || any(greaterThan(s, vec2(1)))) break;
      float gap = c.w - texture(depthMap, s).r;
      // Um acerto sozinho é a própria superfície riscada pelo ruído: só vale sombra com dois seguidos.
      if (gap > 0.02 + d * 0.0012 && gap < 0.6 + len * 0.18) {
        if (near) { lit = smoothstep(0.55, 1.0, t); break; }
        near = true;
      } else near = false;
    }
  }
  o.g = lit;
}
