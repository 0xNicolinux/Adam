#version 450
#include "comum.glsl"
layout(set = 2, binding = 0) uniform sampler2D photoA; // recorte nítido do céu
layout(set = 2, binding = 1) uniform sampler2D photoB;
layout(set = 2, binding = 2) uniform sampler2D skyA;
layout(set = 2, binding = 3) uniform sampler2D skyB;
layout(set = 2, binding = 4) uniform sampler2D noiseMap;
#include "luz.glsl"
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
layout(location = 1) out vec4 motion;
layout(std140, set = 3, binding = 1) uniform Pass { vec4 a; vec4 b; vec4 top; vec4 landA; vec4 landB; vec4 ridge; vec4 more; } P;
// a, b: recortes (centro u, meia largura em voltas, topo, base) · landA, landB: cor do chão distante, distância da primeira serra (0 = sem), tamanho das manchas
// ridge: cor da serra, altura · more: há serras, altura da neve, quanto do chão é água
vec3 photo(sampler2D crop, sampler2D full, vec4 r, float yaw, float peak, vec3 d) {
  vec2 q = uvSky(d, yaw);
  vec3 c = textureLod(full, q, 0.0).rgb;
  float x = fract(q.x - r.x + 0.5) - 0.5;
  vec2 k = vec2(x / r.y * 0.5 + 0.5, (q.y - r.z) / (r.w - r.z));
  float in_ = smoothstep(0.5, 0.47, abs(k.x - 0.5)) * smoothstep(1.0, 0.94, k.y) * step(0.0, k.y);
  if (in_ > 0.0) {
    vec3 s = textureLod(crop, clamp(k, vec2(0.001), vec2(0.999)), 0.0).rgb;
    c = mix(c, s * s * peak, in_); // guardado em raiz quadrada
  }
  return c;
}
// Relevo distante em (x, z): dobras de ruído, com vales entre as cadeias. far corta as oitavas menores que um pixel.
float relief(vec2 p, float far, int octaves) {
  float h = 0.0, amp = 0.56, size = 6400.0, keep = 1.0;
  for (int i = 0; i < octaves; ++i, amp *= 0.40, size *= 0.40) {
    float q = textureLod(noiseMap, p / size + float(i) * vec2(0.171, 0.413), 0.0).r;
    q = q * 2.0 - 1.0;
    float r = 1.0 - (sqrt(q * q + 0.004) - 0.03) * 1.7; // crista arredondada: vista de longe, ponta viva cintila
    h += amp * r * keep * smoothstep(0.06, 0.02, far * 0.002 / size);
    keep = sat(r * 1.3 + 0.1); // o detalhe mora nas cristas; o vale fica liso
  }
  float chain = smoothstep(0.30, 0.62, textureLod(noiseMap, p / 21000.0 + 0.27, 0.0).g);
  float start = -p.y - P.landA.w; // sobe aos poucos a partir da borda da cena
  return P.ridge.w * (0.30 + 0.95 * chain) * max(h - 0.06, 0.0) * smoothstep(0.0, 2600.0, start) * smoothstep(12500.0, 8500.0, start);
}
// O que existe depois da cena: chão até o horizonte e serras, com paralaxe de verdade.
bool beyond(vec3 d, inout vec3 c, out vec3 at) {
  float best = d.y < -1e-4 ? F.eye.y / -d.y : 1e9, top = P.ridge.w * 1.15;
  vec3 eye = F.eye.xyz, n = vec3(0, 1, 0);
  bool hill = false;
  float t = (P.landA.w + eye.z) / max(-d.z, 1e-4), last = min(best, 17500.0);
  if (d.y < 0.0) t = max(t, (eye.y - top) / -d.y); // só onde o raio passa na altura delas
  else last = min(last, (top - eye.y) / max(d.y, 1e-4));
  if (d.z < -1e-3 && P.more.x > 0.0 && t < last) {
    float before = t, t0 = t, g0 = 1e9, g1 = 1e9; // as duas amostras anteriores
    for (int i = 0; i < 80 && t < last; ++i) {
      vec3 p = eye + d * t;
      float gap = p.y - relief(p.xz, t, 4);
      if (gap < 0.0) { hill = true; break; }
      if (g1 < g0 && g1 < gap && g1 < (t - t0) * 0.6) { // passou rente: procura uma crista fina entre as amostras
        float a = t0, b = t;
        for (int j = 0; j < 5; ++j) {
          float u = mix(a, b, 0.38), v = mix(a, b, 0.62);
          vec3 q = eye + d * u, r = eye + d * v;
          float gu = q.y - relief(q.xz, u, 4), gv = r.y - relief(r.xz, v, 4);
          if (min(gu, gv) < 0.0) { before = a, t = gu < 0.0 ? u : v, hill = true; break; }
          if (gu < gv) b = v; else a = u;
        }
        if (hill) break;
      }
      t0 = before, g0 = g1, g1 = gap, before = t;
      t += max(gap * 0.5, t * (0.004 + 0.00035 * float(i))); // passos que crescem: chega longe sem pular a base de um pico
    }
    if (hill) {
      float a = before, b = t;
      for (int i = 0; i < 5; ++i) {
        float m = 0.5 * (a + b);
        vec3 p = eye + d * m;
        if (p.y < relief(p.xz, m, 4)) b = m; else a = m;
      }
      best = b;
    }
  }
  if (best > 1e8) return false;
  vec3 w = eye + d * best;
  float a = textureLod(noiseMap, w.xz / P.landB.w, 0.0).r, b = textureLod(noiseMap, w.zx / (P.landB.w * 0.31) + 0.37, 0.0).g;
  vec3 albedo = mix(P.landA.rgb, P.landB.rgb, smoothstep(0.36, 0.64, a * 0.6 + b * 0.4)) * (0.7 + 0.6 * b);
  float wet = 0.0;
  if (hill) {
    float e = max(best * 0.006, 14.0), h = relief(w.xz, best, 5);
    n = normalize(vec3(h - relief(w.xz + vec2(e, 0), best, 5), e, h - relief(w.xz + vec2(0, e), best, 5)));
    float rill = textureLod(noiseMap, w.xz / 640.0, 0.0).g - 0.5;
    albedo = mix(albedo, P.ridge.rgb * (0.85 + 0.6 * rill), smoothstep(0.93, 0.80, n.y + rill * 0.25));
    if (P.more.y > 0.0) albedo = mix(albedo, vec3(0.78, 0.82, 0.88), smoothstep(0.85, 1.15, w.y / P.more.y + rill * 0.8) * smoothstep(0.50, 0.68, n.y + rill * 0.2));
  } else if (P.more.z > 0.0) {
    float e = textureLod(noiseMap, w.xz / (P.landB.w * 4.3) + 0.61, 0.0).r;
    wet = smoothstep(0.02, -0.02, e * 0.75 + a * 0.25 - mix(0.2, 0.9, P.more.z));
  }
  at = d * best;
  float shade = cloudShade(noiseMap, w);
  vec3 lit = albedo * (F.sunColor.rgb * sat(dot(n, F.sun.xyz)) * shade / PI + skyDiffuse(n));
  if (wet > 0.0) {
    vec3 r = normalize(vec3(d.x, abs(d.y) + 0.02, d.z));
    lit = mix(lit, mix(F.waterDeep.rgb * skyDiffuse(vec3(0, 1, 0)), skyMirror(skyA, skyB, r, 0.25), 0.02 + 0.98 * pow(1.0 - abs(d.y), 5.0)), wet);
  }
  c = mix(c, fogged(skyA, skyB, lit, at), smoothstep(60000.0, 16000.0, best)); // o último trecho se desfaz no horizonte
  return true;
}
void main() {
  vec3 rel = fromScreen(uv, 1.0), d = normalize(rel);
  vec3 up = normalize(vec3(d.x, max(d.y, 0.004), d.z));
  vec3 c = photo(photoA, skyA, P.a, F.env.x, P.top.x, up);
  if (F.env.z > 0.001) c = mix(c, photo(photoB, skyB, P.b, F.env.y, P.top.y, up), F.env.z);
  c *= F.env.w;
  float m = dot(d, F.sun.xyz);
  float disc = smoothstep(cos(F.sun.w * 1.15), cos(F.sun.w), m);
  c += F.sunColor.rgb * disc * 6.0 * F.misc.w;
  c += F.sunColor.rgb * F.fogColor.w * (0.02 * pow(max(m, 0.0), 24.0) + 0.10 * pow(max(m, 0.0), 420.0));
  // Bruma no horizonte, com a mesma conta das montanhas.
  vec3 hazy = fogged(skyA, skyB, c, d * 2600.0);
  c = mix(c, hazy, smoothstep(0.30, 0.0, d.y));
  vec3 at = d * 5000.0;
  if (P.landA.w > 0.0 && F.misc.y < 0.5) {
    if (d.y < 0.0) c = hazy;
    beyond(d, c, at);
  }
  color = vec4(c, 1);
  vec4 now = F.vpNow * vec4(at, 1), old = F.vpOld * vec4(at, 1);
  motion = vec4((now.xy / now.w - old.xy / old.w) * vec2(0.5, -0.5), 0, 1);
}
