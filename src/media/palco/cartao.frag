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
layout(set = 2, binding = 9) uniform sampler2D sunRaw;
layout(std430, set = 2, binding = 10) readonly buffer Loose { Card loose[]; };
layout(std430, set = 2, binding = 11) readonly buffer Stock { Card stock[]; };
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
// Desenho e acabamento da pintura, no espaço do objeto: não escorregam quando ele rola.
// base.w = 1 + acabamento + 8 × desenho + rolagem em voltas (veja "coat" em comandos.cpp).
float grain3(vec3 p, vec3 w, float size) { // ruído projetado pelos três lados
  return texture(noiseMap, p.xy / size).r * w.z + texture(noiseMap, p.xz / size + 0.31).r * w.y + texture(noiseMap, p.zy / size + 0.67).r * w.x;
}
float star(vec2 p, float r) { // estrela de cinco pontas
  float a = mod(atan(p.x, p.y) + PI / 5.0, PI * 0.4) - PI / 5.0, l = length(p);
  vec2 q = vec2(sin(abs(a)), cos(a)) * l - vec2(0, r);
  return dot(q, normalize(vec2(1.0, 0.72))) ;
}
void coat(Card k, vec3 p, vec3 n, vec3 gray, float paint, float line, float nv, inout vec3 c, inout float rough, inout float metal, inout vec3 bump) {
  float code = floor(k.base.w - 1.0 + 1e-4);
  int finish = int(mod(code, 8.0)), design = int(code / 8.0);
  vec3 w = pow(abs(n), vec3(3.0)); w /= w.x + w.y + w.z;
  float side = p.y - p.z; // em volta do casco: contínuo do flanco para o dorso
  float on = 0.0, dark = 0.0;
  if (design == 1) {
    on = smoothstep(0.50, 0.53, grain3(p, w, 7.0) * 0.7 + grain3(p + 5.0, w, 2.6) * 0.3);
    dark = smoothstep(0.55, 0.58, grain3(p + 11.0, w, 6.0) * 0.7 + grain3(p + 3.0, w, 2.2) * 0.3);
  } else if (design == 2) {
    vec2 q = vec2(p.x, side) / 0.42, e = fwidth(q) + 0.02, s = smoothstep(-e, e, sin(q * PI));
    on = abs(s.x - s.y) * smoothstep(-1.2, -1.5, p.x);
  } else if (design == 3) {
    float t = texture(noiseMap, vec2(p.x / 14.0, side / 3.2)).r + 0.35 * texture(noiseMap, vec2(p.x / 7.0, side / 1.5 + 0.4)).g;
    float f = (p.x - 0.35) * 0.34 + (t - 0.68) * 3.6;
    on = smoothstep(0.0, 0.05, f);
    dark = -smoothstep(0.35, 0.0, f) * on; // a ponta da chama é mais clara
  } else if (design == 4) {
    vec2 q = vec2(p.x, side) / 0.62, cell = floor(q);
    float h = hash12(cell + 3.7), g = hash12(cell * 1.7 + 9.1);
    vec2 r = fract(q) - 0.5 - (vec2(h, g) - 0.5) * 0.35;
    float a = h * 6.28;
    r = mat2(cos(a), sin(a), -sin(a), cos(a)) * r;
    float s = star(r, 0.10 + 0.16 * g);
    on = smoothstep(fwidth(s) + 0.005, 0.0, s) * step(0.25, h);
  } else if (design == 5) {
    float q = (p.x + side * 0.55) / 0.95, e = fwidth(q) * 3.2 + 0.03;
    on = smoothstep(-e, e, sin(q * 2.0 * PI));
  } else if (design == 6) {
    on = smoothstep(1.9, -2.9, p.x + (grain3(p, w, 2.0) - 0.5) * 0.5);
  }
  vec3 tone = mix(k.base.rgb, k.stripe.rgb, on);
  tone = dark > 0.0 ? mix(tone, k.base.rgb * 0.30, dark) : mix(tone, min(tone * 1.5 + 0.12, vec3(1)), -dark);
  if (design > 0) c = mix(c, gray * tone, paint * (1.0 - line));
  if (finish == 0) return;
  float all = max(paint, line);
  if (finish == 1) rough = mix(rough, 0.92, all);
  else if (finish == 2) { rough = mix(rough, 0.12, all); c = mix(c, c * c * 0.35 + c * 0.7, all); }
  else if (finish == 3) { // flocos de alumínio sob o verniz
    vec2 f = texture(noiseMap, vec2(p.x, side) * 1.9).ba - 0.5;
    bump.xy += f * 0.30 * all;
    metal = mix(metal, 0.85, all), rough = mix(rough, 0.30, all), c = mix(c, c * 1.25 + 0.02, all);
  } else if (finish == 4) metal = mix(metal, 0.72, all), rough = mix(rough, 0.13, all), c = mix(c, mix(c, vec3(1.0), 0.6), all);
  else if (finish == 5) {
    // Ferrugem: come a tinta em placas, escorre para baixo e deixa a borda descascada.
    float big = grain3(p, w, 8.0), fine = grain3(p + 4.0, w, 2.3), tiny = grain3(p + 9.0, w, 0.7);
    float run = texture(noiseMap, vec2(p.x / 1.3, p.y / 9.0) + 0.2).g * w.z;
    float r = big * 0.46 + fine * 0.30 + tiny * 0.10 + run * 0.20 + 0.03 * (1.0 - w.z);
    float bare = smoothstep(0.445, 0.47, r) * all, lip = smoothstep(0.425, 0.445, r) * all - bare;
    vec3 ox = mix(vec3(0.050, 0.020, 0.012), vec3(0.30, 0.085, 0.022), smoothstep(0.30, 0.55, tiny * 0.6 + fine * 0.4));
    ox = mix(ox, vec3(0.52, 0.22, 0.065), smoothstep(0.52, 0.70, tiny * 0.7 + big * 0.3));
    float stain = smoothstep(0.35, 0.445, r) * all * (1.0 - bare);
    float dust = lum(gray);
    c = mix(c, mix(vec3(lum(c)), c, 0.72) * 0.85, all); // tinta queimada de sol
    c = mix(c, c * vec3(0.80, 0.50, 0.30), stain * 0.75);
    c = mix(c, vec3(0.42, 0.36, 0.28) * dust, max(lip, 0.0) * 0.6);
    c = mix(c, ox * (0.55 + 0.6 * dust), bare);
    bump.xy += (texture(noiseMap, vec2(p.x, side) / 0.9).ba - 0.5) * 0.9 * bare;
    rough = mix(rough, 0.95, max(bare, all * 0.6)), metal *= 1.0 - bare;
  } else if (finish == 6) { // perolada: a cor muda com o ângulo
    vec3 shift = 0.5 + 0.5 * cos(6.2832 * (nv * 0.9 + p.x * 0.05 + vec3(0.0, 0.33, 0.62)));
    c = mix(c, mix(c, c * 0.45 + shift * 0.55 * (0.35 + lum(c)), 0.55), all);
    metal = mix(metal, 0.35, all), rough = mix(rough, 0.20, all);
  }
}
#endif

void main() {
  Card k = id < 65536u ? stock[id] : loose[id - 65536u]; // 65536: Impl::stock
  vec2 uv = pixel / vec2(textureSize(colorMap, 0));
  bool plain = k.kind.w > 0.5;
  vec4 nm = plain ? vec4(0.5, 0.5, 0.5, 0) : texture(normalMap, uv);
#ifdef MINI
  if (k.kind.w > 0.3) discard; // fumaça e figuras de borda macia
#ifdef DEPTH
  float a = texture(colorMap, uv, F.jitter.z - 1.0).a * k.tint.a; // o mesmo recorte da passada de cor
#else
  float a = texture(colorMap, uv).a * k.tint.a;
#endif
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
    motion.z = 1.0, motion.a = q.a * k.tint.a * 0.6;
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
      motion.z = 1.0;
      motion.a = moves ? sat(a * k.tint.a * k.kind.z * 1.5) : 0.0;
      return;
    }
    vec2 roll = vec2(k.base.w, k.base.w * 1.7);
    float puffy = texture(noiseMap, q * 0.13 + roll).r * 0.5 + texture(noiseMap, q * 0.31 - roll).g * 0.32 + texture(noiseMap, q * 0.83 + roll * 1.3).r * 0.18;
    // O ruído come a borda e abre buracos: vira rolo de fumaça, e não bola.
    a = smoothstep(0.02, 0.95, a * 2.3 - puffy * 1.75) * k.tint.a * soft;
    vec3 n = normalize(F.right.xyz * (q.x + (puffy - 0.5)) + vec3(0, 1, 0) * (q.y + (puffy - 0.5)) - F.ahead.xyz * 0.6);
    float wrap = sat(dot(n, F.sun.xyz) * 0.6 + 0.4);
    float shade = shadowMap(sunMap, sunRaw, rel, vec3(0), 0.0, gl_FragCoord.xy);
    col *= mix(1.18, 0.62, smoothstep(0.3, 0.75, puffy));
    vec3 lit = col * (F.sunColor.rgb * (wrap + pow(sat(dot(-v, F.sun.xyz)), 6.0) * 1.5) * shade / PI + skyDiffuse(n));
    lit = fogged(skyA, skyB, lit, rel);
    color = vec4(lit * a, a);
    motion.z = 1.0, motion.a = a * 0.5;
    return;
  }
  vec4 tex = texture(colorMap, uv, F.jitter.z - 1.0);
  float a = tex.a * k.tint.a;
  if (a < 0.004) discard;
  vec3 albedo = tex.rgb / max(tex.a, 1e-3);
  // De meio opaco em diante a passada de profundidade já escondeu o que está atrás: misturar traria o preto do alvo
  // vazio, um pontilhado escuro em cada folha. Abaixo disso a borda segue macia.
  if (F.misc.y < 0.5 && k.kind.w <= 0.3) a = sat(a * 2.0);
  vec4 mat = texture(matMap, uv, F.jitter.z - 0.8); // oclusão, rugosidade, metal, pintura base
  float paint = mat.a, line = nm.a;
  vec3 bare = albedo; // a superfície sem a tinta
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
  // Um fio mais perto que na passada de profundidade: a mesma conta difere no último dígito e deixaria pixels sem cor.
  gl_FragDepth = F.lens.w / max(d, 0.5) * 1.00002;
  // Coberto por algo já resolvido na passada de profundidade: o teste o recusaria no fim, depois de pagar toda a luz.
  if (F.misc.y < 0.5 && d * 0.998 - 0.01 > texelFetch(depthMap, ivec2(gl_FragCoord.xy), 0).r) discard;
  vec3 p = rel * (d / flatDepth);
  vec2 xy = nm.rg * 2.0 - 1.0;
  float rough = clamp(mat.g, 0.045, 1.0), metal = mat.b;
  if (k.base.w > 1.001) { // desfaz a projeção das fotos (0,09 e −0,08 por unidade de profundidade) e a rolagem
    vec2 q = k.rect.xy + k.rect.zw * (local * 0.5 + 0.5);
    float z = (nm.b - 0.5) * k.kind.y, a = fract(k.base.w) * 2.0 * PI, co = cos(a), si = sin(a), nz = sqrt(max(1.0 - dot(xy, xy), 0.03));
    float yy = q.y + 0.08 * z;
    vec3 bump = vec3(0);
    coat(k, vec3(q.x - 0.09 * z, yy * co + z * si, z * co - yy * si), vec3(xy.x, xy.y * co + nz * si, nz * co - xy.y * si), bare, paint, line, nz, albedo, rough, metal, bump);
    xy = clamp(xy + bump.xy, vec2(-0.95), vec2(0.95));
  }
  if (k.uv.x > k.uv.z) xy.x = -xy.x;
  xy = vec2(xy.x * turn.x - xy.y * turn.y, xy.x * turn.y + xy.y * turn.x);
  vec3 n = normalize(F.right.xyz * xy.x + vec3(0, xy.y, 0) - F.ahead.xyz * sqrt(max(1.0 - dot(xy, xy), 0.03)));
  rough = calmRough(n, rough);
  // Molhado na chuva: mais escuro e mais liso.
  float wet = F.bounce.w * sat(n.y * 0.6 + 0.5);
  albedo *= 1.0 - 0.35 * wet;
  rough = mix(rough, 0.18, wet * 0.6);
  vec3 f0 = mix(vec3(0.04), albedo, metal), diffuse = albedo * (1.0 - metal);
  float through = k.stripe.w;
  vec2 ss = F.misc.y > 0.5 ? vec2(1) : texelFetch(aoMap, ivec2(gl_FragCoord.xy), 0).rg;
  // Na sombra a figura gira para o sol: sem afastar o ponto, ela escureceria a própria metade.
  float away = k.kind.y > 0.01 ? k.kind.y * 0.6 : abs(k.rect.z) * 0.5;
  float shade = shadowMap(sunMap, sunRaw, p + F.sun.xyz * away, n, 0.12, gl_FragCoord.xy) * ss.g;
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
