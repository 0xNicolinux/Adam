#version 450
#include "comum.glsl"
struct Card { vec4 at, rect, uv, tint, vel, kind, base, stripe; };
layout(set = 2, binding = 0) uniform sampler2D colorMap;
layout(set = 2, binding = 1) uniform sampler2D normalMap;
layout(set = 2, binding = 2) uniform sampler2D matMap;
#ifndef MINI
layout(set = 2, binding = 3) uniform sampler2D skyA;
layout(set = 2, binding = 4) uniform sampler2D skyB;
layout(set = 2, binding = 5) uniform sampler2DShadow sunMap;
layout(set = 2, binding = 6) uniform sampler2D aoMap;
layout(set = 2, binding = 7) uniform sampler2D noiseMap;
layout(set = 2, binding = 8) uniform sampler2D depthMap;
layout(std430, set = 2, binding = 9) readonly buffer Loose { Card loose[]; };
layout(std430, set = 2, binding = 10) readonly buffer Stock { Card stock[]; };
#include "luz.glsl"
layout(location = 0) out vec4 color;
layout(location = 1) out vec4 motion;
#else
layout(std430, set = 2, binding = 3) readonly buffer Loose { Card loose[]; };
layout(std430, set = 2, binding = 4) readonly buffer Stock { Card stock[]; };
#endif
layout(location = 0) in vec2 pixel;
layout(location = 1) in vec3 rel;
layout(location = 2) flat in uint id;
layout(location = 3) in vec4 now;
layout(location = 4) in vec4 old;
layout(location = 5) in vec2 turn;
layout(location = 6) in vec2 local;
layout(set = 3, binding = 1) uniform Pass { vec4 part; } P;

#ifndef MINI
// Redemoinho: parede que gira, miolo mais ralo e uma saia de poeira no pé. x, z em torno do eixo; y desde o chão.
// O desenho vem de ruído em coordenadas de cilindro; cada oitava gira no próprio passo, e por isso ele se refaz sem repetir.
float vortex(vec3 p, Card k, float lod, bool fine) {
  float H = k.uv.x, h = p.y / H, t = F.eye.w, seed = k.at.w;
  if (h < 0.0 || h > 1.0) return 0.0;
  float sway = k.uv.z * 0.55 * sat(h * 4.0);
  p.x -= k.base.x * p.y + sway * (sin(h * 5.0 - t * 0.55 + seed) + 0.45 * sin(h * 11.0 - t * 1.1 + seed * 2.0));
  p.z -= k.base.y * p.y + sway * cos(h * 4.3 - t * 0.47 + seed * 1.7);
  float r = length(p.xz), a = atan(p.z, p.x) / (2.0 * PI);
  float R = mix(k.uv.y, k.uv.z, pow(h, 1.35)) * (1.0 + 0.10 * sin(h * 23.0 - t * 1.3 + seed));
  float q = r / R, w = t * k.base.z;
  if (q > 1.54 && (r > k.uv.w * 1.36 || p.y > k.uv.w * 0.6)) return 0.0; // fora da coluna e da saia: nem lê o ruído
  float v = p.y / (2.0 * PI * max(k.uv.y, 1.0)); // mesma escala na volta e na altura
  // As faixas sobem em espiral; quanto menor o detalhe, mais depressa gira.
  float n = textureLod(noiseMap, vec2(a * 2.0 - w * 2.0 - v * 1.6 + q * 0.16, v * 0.8 - t * 0.05 + seed), lod + 1.0).r * 0.46;
  n += textureLod(noiseMap, vec2(a * 5.0 - w * 6.2 - v * 4.4 + q * 0.35, v * 2.0 - t * 0.14 + seed * 1.3), lod + 2.3).g * 0.31;
  if (fine) n += textureLod(noiseMap, vec2(a * 14.0 - w * 19.0 - v * 13.0 + q * 0.8, v * 5.5 - t * 0.4), lod + 3.8).r * 0.23;
  else n += 0.115;
  n = sat((n - 0.27) * 2.4);
  float top = 1.0 - smoothstep(0.55, 1.0, h + (0.5 - n) * 0.45);
  float wall = smoothstep(1.22, 0.86, q + (0.5 - n) * 0.62) * (0.45 + 0.55 * smoothstep(0.05, 0.75, q));
  float d = wall * (0.24 + 0.76 * smoothstep(0.15, 0.80, n) * (0.4 + 0.6 * n)) * top;
  // A saia rola devagar, mais larga que a coluna.
  if (k.uv.w > 0.0) {
    float S = k.uv.w, m = textureLod(noiseMap, vec2(a * 4.0 - w * 1.6 + r / S * 0.6, p.y / S * 0.8 + r / S * 0.9 - t * 0.05), lod + 1.0).r * 0.6
        + textureLod(noiseMap, vec2(a * 13.0 - w * 6.0 + r / S * 2.0, p.y / S * 2.6 + r / S * 1.7 - t * 0.11), lod + 2.0).g * 0.4;
    m = sat((m - 0.30) * 2.4);
    float high = S * 0.42 * (0.35 + m) * smoothstep(1.05, 0.35, r / S);
    d += 0.75 * smoothstep(high, high * 0.25, p.y) * smoothstep(1.0, 0.55, r / S + (0.5 - m) * 0.7) * (0.25 + 0.75 * m);
  }
  return d;
}
vec4 column(Card k, vec3 dir, float stop, out float mid) {
  vec3 ro = F.eye.xyz - k.at.xyz;
  // Limite: cilindro inclinado que cobre coluna, saia e balanço.
  float W = k.rect.z * 0.5;
  vec2 lean = k.base.xy, o = ro.xz - lean * ro.y, e = dir.xz - lean * dir.y;
  float A = dot(e, e), B = dot(o, e), C = dot(o, o) - W * W, D = B * B - A * C;
  mid = 0.0;
  if (D <= 0.0) return vec4(0);
  D = sqrt(D);
  float t0 = (-B - D) / A, t1 = (-B + D) / A;
  float y0 = -ro.y / dir.y, y1 = (k.uv.x - ro.y) / dir.y;
  t0 = max(max(t0, min(y0, y1)), 0.5), t1 = min(min(t1, max(y0, y1)), stop);
  if (t1 <= t0) return vec4(0);
  int STEPS = int(F.detail.w);
  float dt = (t1 - t0) / float(STEPS), t = t0 + dt * ign(gl_FragCoord.xy), left = 1.0, dense = k.base.w;
  float lod = clamp(log2(max(t0, 1.0) / F.ahead.w / F.size.y * 2.0 * 512.0 / (2.0 * PI * max(k.uv.y, 1.0))), 0.0, 5.0);
  float glow = 0.42 + 0.5 * pow(sat(dot(dir, F.sun.xyz)), 5.0), sumd = 0.0;
  vec3 light = vec3(0), sky = skyDiffuse(vec3(0, 1, 0)), low = skyDiffuse(vec3(0, -0.4, 0));
  float reach = max(k.uv.y, 2.0) * 0.55;
  for (int i = 0; i < STEPS; ++i, t += dt) {
    vec3 p = ro + dir * t;
    float d = vortex(p, k, lod, true);
    if (d < 0.004) continue;
    float s = d * 0.35 + vortex(p + F.sun.xyz * reach * 0.45, k, lod, false) * 0.7 + vortex(p + F.sun.xyz * reach * 1.7, k, lod, false) * 1.9;
    float sun = exp(-s * dense * reach * 1.6) * 0.88 + 0.12 * exp(-s * dense * reach * 0.3);
    vec3 c = F.sunColor.rgb * sun * glow + mix(low, sky, sat(0.35 + p.y / k.uv.x)) * 0.8 * exp(-s * dense * reach * 0.45);
    float a = 1.0 - exp(-d * dense * dt);
    light += left * a * c, mid += left * a * t, sumd += left * a;
    left *= 1.0 - a;
    if (left < 0.02) { left = 0.0; break; }
  }
  mid /= max(sumd, 1e-4);
  return vec4(light * k.tint.rgb, 1.0 - left);
}
#endif

void main() {
  Card k = id < 65536u ? stock[id] : loose[id - 65536u]; // 65536: Impl::stock
  vec2 uv = pixel / vec2(textureSize(colorMap, 0));
  bool plain = k.kind.w > 0.5;
  vec4 nm = plain ? vec4(0.5, 0.5, 0.5, 0) : texture(normalMap, uv);
#ifdef MINI
  if (k.kind.w > 0.3) discard; // fumaça e figuras de borda macia
  float a = texture(colorMap, uv).a * k.tint.a;
  if (a < 0.5) discard;
#ifdef DEPTH
  gl_FragDepth = gl_FragCoord.z;
  float d = distOf(gl_FragCoord.z) - (nm.b - 0.5) * k.kind.y;
  gl_FragDepth = F.lens.w / max(d, 0.5);
#endif
#else
  motion = vec4(now.xy / now.w - old.xy / old.w, 0, 1) * vec4(0.5, -0.5, 0, 1);
  vec3 v = -normalize(rel);
  float flatDepth = distOf(gl_FragCoord.z);
  gl_FragDepth = gl_FragCoord.z;
  if (k.kind.w > 2.5) {
    vec3 dir = -v;
    float scale = length(rel) / flatDepth, mid;
    float stop = F.misc.y > 0.5 ? 1e5 : texelFetch(depthMap, ivec2(gl_FragCoord.xy), 0).r * scale;
    vec4 q = column(k, dir, stop, mid);
    if (q.a < 0.003) discard;
    vec3 lit = fogged(skyA, skyB, q.rgb / q.a, dir * mid);
    color = vec4(lit * q.a, q.a) * k.tint.a;
    motion.a = q.a * k.tint.a * 0.6;
    return;
  }
  if (plain) {
    // Fumaça, poeira, faíscas e riscos: some ao encostar em superfícies.
    vec2 q = local;
    float a, soft = 1.0;
    if (k.kind.w > 1.5) a = sat(1.0 - q.x * q.x) * sat(1.0 - q.x * q.x);
    else { // o contorno se deforma com o ruído: baforadas em fila não viram bolas
      vec2 bend = texture(noiseMap, q * 0.17 + vec2(k.base.w * 2.3, -k.base.w)).rg - 0.5;
      vec2 e = q + bend * 1.1 * step(k.kind.z, 0.0);
      float r = max(dot(e, e), dot(q, q) * 0.98); a = sat(1.0 - r); a = a * a;
    }
    float scene = texelFetch(depthMap, ivec2(gl_FragCoord.xy), 0).r;
    if (F.misc.y < 0.5) soft = sat((scene - flatDepth) / max(k.rect.w * 0.35, 0.05) + 0.02);
    vec3 col = k.tint.rgb;
    if (k.kind.z > 0.0) { // luz própria, soma
      color = vec4(col * a * k.tint.a * k.kind.z * soft, 0);
      // Só cobre o movimento do fundo se disse o próprio; senão a chama seria arrastada com a paisagem.
      bool moves = k.kind.w > 1.5 ? k.kind.x != 0.0 || k.kind.y != 0.0 : k.vel.x != 0.0 || k.vel.y != 0.0;
      motion.a = moves ? sat(a * k.tint.a * k.kind.z * 1.5) : 0.0;
      return;
    }
    vec2 roll = vec2(k.base.w, k.base.w * 1.7);
    float puffy = texture(noiseMap, q * 0.13 + roll).r * 0.5 + texture(noiseMap, q * 0.31 - roll).g * 0.32 + texture(noiseMap, q * 0.83 + roll * 1.3).r * 0.18;
    // O ruído come a borda e abre buracos: vira rolo de fumaça, e não bola.
    a = smoothstep(0.02, 0.95, a * 2.3 - puffy * 1.75) * k.tint.a * soft;
    vec3 n = normalize(F.right.xyz * (q.x + (puffy - 0.5)) + vec3(0, 1, 0) * (q.y + (puffy - 0.5)) - F.ahead.xyz * 0.6);
    float wrap = sat(dot(n, F.sun.xyz) * 0.6 + 0.4);
    float shade = shadowMap(sunMap, rel, vec3(0), 0.0, gl_FragCoord.xy);
    col *= mix(1.18, 0.62, smoothstep(0.3, 0.75, puffy));
    vec3 lit = col * (F.sunColor.rgb * (wrap + pow(sat(dot(-v, F.sun.xyz)), 6.0) * 1.5) * shade / PI + skyDiffuse(n));
    lit = fogged(skyA, skyB, lit, rel);
    color = vec4(lit * a, a);
    motion.a = a * 0.5;
    return;
  }
  vec4 tex = texture(colorMap, uv, -1.0);
  float a = tex.a * k.tint.a;
  if (a < 0.004) discard;
  vec3 albedo = tex.rgb / max(tex.a, 1e-3);
  vec4 mat = texture(matMap, uv, -0.8); // oclusão, rugosidade, metal, pintura base
  float paint = k.base.w * mat.a, line = k.base.w * nm.a;
  // A pintura multiplica o cinza da superfície, então arranhões e sujeira continuam por cima.
  if (k.base.w > 0.0) {
    albedo = mix(albedo, albedo * k.base.rgb, mat.a);
    albedo = mix(albedo, albedo * k.stripe.rgb, nm.a);
  }
  albedo *= k.tint.rgb;
  if (k.kind.z < 0.0) { // imagem que já vem iluminada
    color = vec4(albedo * -k.kind.z * a, a);
    motion.a = a;
    return;
  }
  float d = flatDepth - (nm.b - 0.5) * k.kind.y;
  gl_FragDepth = F.lens.w / max(d, 0.5);
  // Coberto por algo já resolvido na passada de profundidade: o teste o recusaria no fim, depois de pagar toda a luz.
  if (F.misc.y < 0.5 && d * 0.998 - 0.01 > texelFetch(depthMap, ivec2(gl_FragCoord.xy), 0).r) discard;
  vec3 p = rel * (d / flatDepth);
  vec2 xy = nm.rg * 2.0 - 1.0;
  if (k.uv.x > k.uv.z) xy.x = -xy.x;
  xy = vec2(xy.x * turn.x - xy.y * turn.y, xy.x * turn.y + xy.y * turn.x);
  vec3 n = normalize(F.right.xyz * xy.x + vec3(0, xy.y, 0) - F.ahead.xyz * sqrt(max(1.0 - dot(xy, xy), 0.03)));
  float rough = clamp(mat.g, 0.045, 1.0), metal = mat.b;
  // Molhado na chuva: mais escuro e mais liso.
  float wet = F.bounce.w * sat(n.y * 0.6 + 0.5);
  albedo *= 1.0 - 0.35 * wet;
  rough = mix(rough, 0.18, wet * 0.6);
  vec3 f0 = mix(vec3(0.04), albedo, metal), diffuse = albedo * (1.0 - metal);
  float through = k.stripe.w;
  vec2 ss = F.misc.y > 0.5 ? vec2(1) : texelFetch(aoMap, ivec2(gl_FragCoord.xy), 0).rg;
  // Na sombra a figura gira para o sol: sem afastar o ponto, ela escureceria a própria metade.
  float away = k.kind.y > 0.01 ? k.kind.y * 0.6 : abs(k.rect.z) * 0.5;
  float shade = shadowMap(sunMap, p + F.sun.xyz * away, n, 0.12, gl_FragCoord.xy) * ss.g;
  shade *= cloudShade(noiseMap, p + F.eye.xyz) * mix(1.0, sat(mat.r * 1.6), 0.6);
  float ao = mat.r * ss.r;
  float nv = sat(dot(n, v));
  vec3 c0 = sunLight(n, v, diffuse, f0, rough, through) * shade;
  vec3 sky = skyDiffuse(n);
  if (through > 0.0) sky = mix(sky, skyDiffuse(-n), 0.3);
  vec3 r = reflect(-v, n);
  float so = sat(pow(nv + ao, exp2(-16.0 * rough - 1.0)) - 1.0 + ao); // oclusão especular de Lagarde
  c0 += diffuse * sky * ao / 1.0 + skyMirror(skyA, skyB, r, rough) * envBrdf(f0, rough, nv) * so;
  if (k.kind.z > 0.0) c0 += albedo * k.kind.z * smoothstep(0.55, 0.95, max(tex.r, max(tex.g, tex.b)) / max(tex.a, 0.01));
  c0 = fogged(skyA, skyB, c0, p);
  color = vec4(c0 * a, a);
  motion.a = a;
#endif
}
