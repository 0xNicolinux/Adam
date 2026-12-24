#version 450
#include "comum.glsl"
// Antisserrilhado temporal que também amplia: cada quadro traz amostras em pontos diferentes, e cada pixel da saída
// junta as que caíram perto dele. A história pode ser maior que a cena; o alfa dela conta quantas amostras já tem.
layout(set = 2, binding = 0) uniform sampler2D nowMap;
layout(set = 2, binding = 1) uniform sampler2D oldMap;
layout(set = 2, binding = 2) uniform sampler2D motionMap;
layout(set = 2, binding = 3) uniform sampler2D depthMap;
layout(set = 2, binding = 4) uniform sampler2D depthOld;
layout(std140, set = 3, binding = 1) uniform Pass { vec4 p; vec4 size; } P;
// p: 1 = sem história, 1 = só acumula, 1 = a cor já vem apertada, limite de amostras · size: saída e inversos
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
vec3 ycc(vec3 c) { return vec3(dot(c, vec3(0.25, 0.5, 0.25)), dot(c, vec3(0.5, 0, -0.5)), dot(c, vec3(-0.25, 0.5, -0.25))); }
vec3 rgb(vec3 c) { float t = c.x - c.z; return vec3(t + c.y, c.x + c.z, t - c.y); }
vec3 squash(vec3 c) { return c / (1.0 + max(c.r, max(c.g, c.b))); }
vec3 now(ivec2 q) { vec3 c = texelFetch(nowMap, q, 0).rgb; return P.p.z > 0.5 ? c : squash(c); }
vec4 history(vec2 q) { // Catmull-Rom em 5 leituras: não borra ao reprojetar
  vec2 s = q * P.size.xy, c = floor(s - 0.5) + 0.5, f = s - c;
  vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f)), w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
  vec2 w2 = f * (0.5 + f * (2.0 - 1.5 * f)), w3 = f * f * (-0.5 + 0.5 * f), w12 = w1 + w2;
  vec2 t0 = (c - 1.0) * P.size.zw, t3 = (c + 2.0) * P.size.zw, t12 = (c + w2 / w12) * P.size.zw;
  vec4 mid = texture(oldMap, t12);
  vec4 r = vec4(texture(oldMap, vec2(t12.x, t0.y)).rgb, 1) * w12.x * w0.y + vec4(texture(oldMap, vec2(t0.x, t12.y)).rgb, 1) * w0.x * w12.y +
           vec4(mid.rgb, 1) * w12.x * w12.y + vec4(texture(oldMap, vec2(t3.x, t12.y)).rgb, 1) * w3.x * w12.y +
           vec4(texture(oldMap, vec2(t12.x, t3.y)).rgb, 1) * w12.x * w3.y;
  return vec4(max(r.rgb / r.a, vec3(0)), mid.a);
}
void main() {
  ivec2 top = ivec2(F.size.xy) - 1;
  float ratio = max(P.size.x * F.size.z, 1.0); // quanto a saída é maior que a cena
  // Onde este ponto da saída caiu na cena tremida, e as nove amostras em volta.
  vec2 at = uv * F.size.xy + F.jitter.xy;
  ivec2 base = clamp(ivec2(floor(at)), ivec2(0), top), best = base;
  vec3 m1 = vec3(0), m2 = vec3(0), sum = vec3(0), lo = vec3(1e9), hi = vec3(-1e9);
  float near = 1e9, total = 0.0, heavy = 0.0, tight = 1.45 + 0.7 * (ratio - 1.0);
  for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) {
    ivec2 q = clamp(base + ivec2(x, y), ivec2(0), top);
    vec3 c = ycc(now(q));
    vec2 o = (vec2(base + ivec2(x, y)) + 0.5 - at) * tight;
    float w = exp(-2.29 * dot(o, o)); // perto de Blackman-Harris
    sum += c * w; total += w; heavy = max(heavy, w);
    m1 += c; m2 += c * c; lo = min(lo, c); hi = max(hi, c);
    float d = texelFetch(depthMap, q, 0).r;
    if (d < near) { near = d; best = q; }
  }
  // A média entre vizinhos só borra quando há história para dar o detalhe: sem ela, vale do mesmo jeito.
  vec3 here = clamp(sum / total, lo, hi);
  if (P.p.y > 0.5) { // captura: média pesada das amostras do mesmo instante
    vec4 old = P.p.x > 0.5 ? vec4(0) : texelFetch(oldMap, ivec2(gl_FragCoord.xy), 0);
    float w = max(total, 1e-3);
    color = vec4((old.rgb * old.a + max(rgb(here), vec3(0)) * w) / (old.a + w), old.a + w);
    return;
  }
  vec4 motion = texelFetch(motionMap, best, 0);
  vec2 v = motion.xy, q = uv - v;
  float live = sat(motion.z); // fumaça e brilhos mudam por dentro: a história deles envelhece antes
  bool lost = P.p.x > 0.5 || any(lessThan(q, vec2(0))) || any(greaterThan(q, vec2(1)));
  if (!lost) {
    // Acabou de aparecer: no quadro anterior, tudo em volta deste ponto estava bem mais perto da câmera.
    vec3 rel = fromScreen((vec2(best) + 0.5) * F.size.zw, near);
    float was = (F.vpOld * vec4(rel, 1)).w, far = 0.0;
    vec2 old = q * F.size.xy - 0.5;
    for (int y = 0; y <= 1; ++y) for (int x = 0; x <= 1; ++x)
      far = max(far, texelFetch(depthOld, clamp(ivec2(floor(old)) + ivec2(x, y), ivec2(0), top), 0).r);
    lost = far < was * 0.9 - 0.3;
  }
  if (lost) { color = vec4(max(rgb(here), vec3(0)), heavy); return; }
  vec4 past = history(q);
  vec3 old = ycc(past.rgb);
  float speed = length(v * P.size.xy), count = past.a;
  m1 /= 9.0;
  vec3 dev = sqrt(max(m2 / 9.0 - m1 * m1, vec3(0)));
  // Parado e com muitas amostras, a caixa abre: um fio fino que some por um quadro não pisca. Correndo, ela fecha.
  float calm = sat(1.0 - speed / 6.0) * sat(count / 8.0) * (1.0 - live);
  vec3 span = dev * mix(1.15, 1.7, calm) + 1e-4;
  vec3 k = abs((old - m1) / span);
  float over = max(k.x, max(k.y, k.z));
  if (over > 1.0) {
    old = m1 + (old - m1) / over;
    count = mix(count, min(count, 5.0), sat((over - 1.0) * 0.7)); // a cena mudou aqui: aprende mais depressa
  }
  count = min(count, mix(P.p.w, 4.0, max(live, 0.8 * sat(speed / 10.0))));
  float w = max(heavy, 0.02);
  color = vec4(max(rgb(mix(old, here, w / (count + w))), vec3(0)), min(count + w, P.p.w));
}
