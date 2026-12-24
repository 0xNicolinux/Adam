#version 450
#include "comum.glsl"
layout(set = 2, binding = 0) uniform sampler2DArray ground;  // cor e altura
layout(set = 2, binding = 1) uniform sampler2DArray relief;  // normal, rugosidade, oclusão
layout(set = 2, binding = 2) uniform sampler2D skyA;
layout(set = 2, binding = 3) uniform sampler2D skyB;
layout(set = 2, binding = 4) uniform sampler2DShadow sunMap;
layout(set = 2, binding = 5) uniform sampler2D aoMap;
layout(set = 2, binding = 6) uniform sampler2D noiseMap;
layout(set = 2, binding = 7) uniform sampler2D sunRaw;
#include "luz.glsl"
#include "recorte.glsl"
layout(location = 0) in vec3 rel;
layout(location = 1) in vec3 nor;
layout(location = 2) in vec4 wa;
layout(location = 3) in vec4 wb;
layout(location = 4) in vec4 now;
layout(location = 5) in vec4 old;
layout(location = 6) in float fill;
layout(location = 0) out vec4 color;
layout(location = 1) out vec4 motion;
layout(std140, set = 3, binding = 1) uniform Pass { vec4 part; vec4 layA; vec4 layB; vec4 sizA; vec4 sizB; } P;

void sampleLayer(float layer, float size, vec3 world, vec3 n, out vec4 c, out vec4 m) {
  // Encosta íngreme: projeta de lado, para a textura não esticar.
  vec3 an = abs(n);
  vec2 p = an.y > 0.62 ? world.xz : an.z > an.x ? world.xy : world.zy;
  vec2 q = p / size;
  // Duas escalas giradas, trocadas por uma mancha larga: o ladrilho deixa de se repetir.
  float patch_ = smoothstep(0.42, 0.58, texture(noiseMap, p / (size * 9.0)).b);
  vec2 q2 = mat2(0.8, -0.6, 0.6, 0.8) * q * 0.61 + 0.37;
  float far = smoothstep(60.0, 420.0, length(rel));
  c = mix(texture(ground, vec3(q, layer)), texture(ground, vec3(q2, layer)), patch_);
  m = mix(texture(relief, vec3(q, layer)), texture(relief, vec3(q2, layer)), patch_);
  if (far > 0.01) {
    vec4 b = texture(ground, vec3(q * 0.13, layer));
    c.rgb = mix(c.rgb, c.rgb * 0.45 + b.rgb * 0.55, far);
  }
}
void main() {
  if (F.misc.y > 0.5 && rel.y + F.eye.y < F.water.x - 0.02) discard;
  if (P.part.z > 0.5 && openAt(rel, gl_FragCoord.xy)) discard;
  vec3 world = rel + F.eye.xyz, n = normalize(nor), v = -normalize(rel);
  vec4 ws[2] = vec4[](wa, wb);
  vec4 ls[2] = vec4[](P.layA, P.layB), ss_[2] = vec4[](P.sizA, P.sizB);
  vec4 cs[8], ms[8];
  float hs[8], top = 0.0;
  for (int i = 0; i < 8; ++i) {
    float w = ws[i >> 2][i & 3];
    hs[i] = 0.0;
    if (w < 0.02) continue;
    sampleLayer(ls[i >> 2][i & 3], ss_[i >> 2][i & 3], world, n, cs[i], ms[i]);
    hs[i] = w + cs[i].a * 0.45 * smoothstep(0.0, 0.25, w); // pedra aparece entre a areia, e não por cima
    top = max(top, hs[i]);
  }
  vec4 c = vec4(0), m = vec4(0);
  float sum = 1e-5;
  for (int i = 0; i < 8; ++i) {
    float w = max(hs[i] - (top - 0.16), 0.0) * step(0.001, hs[i]);
    if (w <= 0.0) continue;
    c += cs[i] * w; m += ms[i] * w; sum += w;
  }
  c /= sum; m /= sum;
  // Variação larga de tom, como manchas de solo e de umidade.
  float macro = texture(noiseMap, world.xz / 210.0).r * 0.6 + texture(noiseMap, world.xz / 57.0).g * 0.4;
  vec3 albedo = c.rgb * mix(0.72, 1.24, macro);
  vec2 xy = (m.rg * 2.0 - 1.0) * mix(1.0, 0.35, smoothstep(30.0, 300.0, length(rel)));
  vec3 t = normalize(vec3(n.y, -n.x, 0) + vec3(1e-4, 0, 0)), b = cross(t, n);
  vec3 nn = normalize(t * xy.x + b * -xy.y + n * sqrt(max(1.0 - dot(xy, xy), 0.05)));
  float rough = calmRough(nn, m.b), ao = m.a;
  // Margem: areia encharcada escurece e espelha.
  float shore = F.water.w * smoothstep(1.1, 0.0, world.y - F.water.x + (macro - 0.5) * 0.8);
  float wet = max(shore, F.bounce.w * sat(n.y));
  albedo *= 1.0 - 0.45 * wet;
  rough = mix(rough, 0.16, wet * 0.75);
  nn = normalize(mix(nn, n, wet * 0.5));
  vec2 ss = F.misc.y > 0.5 ? vec2(1) : texelFetch(aoMap, ivec2(gl_FragCoord.xy), 0).rg;
  float shade = shadowMap(sunMap, sunRaw, rel, n, 0.25, gl_FragCoord.xy) * ss.g * cloudShade(noiseMap, world);
  float nv = sat(dot(nn, v));
  ao *= ss.r * exp2(fill * 2.0);
  vec3 col = sunLight(nn, v, albedo, vec3(0.04), rough, 0.0) * shade;
  col += albedo * skyDiffuse(nn) * ao;
  col += skyMirror(skyA, skyB, reflect(-v, nn), rough) * envBrdf(vec3(0.04), rough, nv) * sat(ao * ao) * min(1.0, exp2(fill * 2.0));
  color = vec4(fogged(skyA, skyB, col, rel), 1);
  motion = vec4((now.xy / now.w - old.xy / old.w) * vec2(0.5, -0.5), 0, 1);
}
