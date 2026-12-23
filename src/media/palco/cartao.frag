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
layout(std430, set = 2, binding = 9) readonly buffer Cards { Card c[]; };
#include "luz.glsl"
layout(location = 0) out vec4 color;
layout(location = 1) out vec4 motion;
#else
layout(std430, set = 2, binding = 3) readonly buffer Cards { Card c[]; };
#endif
layout(location = 0) in vec2 uv;
layout(location = 1) in vec3 rel;
layout(location = 2) flat in uint id;
layout(location = 3) in vec4 now;
layout(location = 4) in vec4 old;
layout(location = 5) in vec2 turn;
layout(location = 6) in vec2 local;
layout(set = 3, binding = 1) uniform Pass { vec4 part; } P;

void main() {
  Card k = c[id];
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
      motion.a = 0.0;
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
  vec4 tex = texture(colorMap, uv, -0.6);
  float a = tex.a * k.tint.a;
  if (a < 0.004) discard;
  vec3 albedo = tex.rgb / max(tex.a, 1e-3);
  vec4 mat = texture(matMap, uv, -0.4); // oclusão, rugosidade, metal, pintura base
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
