#version 450
#include "comum.glsl"
layout(set = 2, binding = 0) uniform sampler2D mirrorMap;
layout(set = 2, binding = 1) uniform sampler2D depthMap;
layout(set = 2, binding = 2) uniform sampler2D skyA;
layout(set = 2, binding = 3) uniform sampler2D skyB;
layout(set = 2, binding = 4) uniform sampler2DShadow sunMap;
layout(set = 2, binding = 5) uniform sampler2D noiseMap;
layout(set = 2, binding = 6) uniform sampler2D sunRaw;
#include "luz.glsl"
#include "ondas.glsl"
layout(location = 0) in vec3 rel;
layout(location = 1) in vec4 now;
layout(location = 2) in vec4 old;
layout(location = 3) in vec2 flat_;
layout(location = 0) out vec4 color;
layout(location = 1) out vec4 motion;

// Inclinação de ondulações vindas de um ruído contínuo, em três oitavas que andam em direções diferentes.
vec2 ripple(vec2 p, float t, float size, vec2 dir) {
  vec2 q = p / size + dir * t;
  return texture(noiseMap, q).ba * 2.0 - 1.0;
}
void main() {
  if (F.wind.w > 0.0 && rel.z + F.eye.z < -F.wind.w * 0.8) discard; // daí em diante é o fundo distante, em ceu.frag
  float d = distOf(gl_FragCoord.z), t = F.eye.w, dist = length(rel);
  vec3 v = -rel / dist;
  float crest;
  vec2 s = swellSlope(flat_, t, d, crest);
  float gust = 0.55 + 0.9 * texture(noiseMap, flat_ / 260.0 + F.wind.xy * t * 0.004).r; // rajadas riscam a superfície
  float chop = (0.10 + F.water.y * 0.12) * gust;
  float f1 = exp(-dist / 900.0), f2 = exp(-dist / 260.0), f3 = exp(-dist / 80.0);
  s += ripple(flat_, t, 61.0, vec2(0.021, 0.012)) * chop * 1.1 * f1;
  s += ripple(flat_ * vec2(1.0, 1.3), t, 23.0, vec2(-0.035, 0.045)) * chop * 1.1 * f1;
  s += ripple(flat_.yx, t, 8.7, vec2(0.075, 0.06)) * chop * 0.9 * f2;
  s += ripple(flat_, t, 3.1, vec2(-0.16, 0.13)) * chop * 0.65 * f3;
  vec3 n = normalize(vec3(-s.x, 1.0, -s.y));
  // O que a distância apaga da normal volta como rugosidade: o brilho do sol alarga em vez de cintilar.
  float rough = clamp(F.waterDeep.a + chop * (0.42 * (1.0 - f1) + 0.34 * (1.0 - f2) + 0.18 * (1.0 - f3)) + length(fwidth(n)) * 0.25, 0.03, 0.5);
  if (dot(n, v) < 0.02) n = normalize(n + v * (0.03 - dot(n, v)));
  float nv = sat(dot(n, v));
  float fres = 0.02 + 0.98 * pow(1.0 - nv, 5.0) * (1.0 - rough * 0.55);
  // Reflexo planar deslocado pela onda; onde não há nada, o céu.
  vec2 uv = gl_FragCoord.xy * F.size.zw;
  vec2 bend = vec2(dot(n, F.right.xyz), -dot(n, vec3(F.ahead.x, 0, F.ahead.z))) * vec2(0.32, 0.55) * sat(28.0 / d + 0.12);
  vec2 ruv = clamp(uv + bend, vec2(0.002), vec2(0.998));
  vec3 mirror = textureLod(mirrorMap, ruv, 0.0).rgb * 0.4 + textureLod(mirrorMap, ruv + vec2(0.0, rough * 0.05), 0.0).rgb * 0.3 + textureLod(mirrorMap, ruv - vec2(0.0, rough * 0.03), 0.0).rgb * 0.3;
  // Coluna d'água até o fundo, com absorção de Beer.
  float bed = texelFetch(depthMap, ivec2(gl_FragCoord.xy), 0).r;
  float through = max((bed - d) * dist / d, 0.0);
  float deep = min(through, 60.0);
  vec3 absorb = exp(-F.waterClear.rgb * deep);
  float shade = shadowMap(sunMap, sunRaw, rel, vec3(0, 1, 0), 0.3, gl_FragCoord.xy) * cloudShade(noiseMap, rel + F.eye.xyz);
  vec3 light = F.sunColor.rgb * max(F.sun.y, 0.05) * shade / PI + skyDiffuse(vec3(0, 1, 0));
  vec3 body = F.waterDeep.rgb * light * (1.0 - absorb);
  // Luz que atravessa a crista da onda.
  body += F.waterDeep.rgb * vec3(0.6, 1.5, 1.3) * F.sunColor.rgb * pow(sat(dot(-v, F.sun.xyz)), 3.0) * sat(crest * 1.6) * 0.25 * shade;
  vec3 spec = sunLight(n, v, vec3(0), vec3(0.02), max(rough, 0.05), 0.0) * shade;
  spec = min(spec, vec3(60.0));
  // Espuma na margem e nas cristas.
  float fn = texture(noiseMap, flat_ / 7.0 + vec2(t * 0.02, 0)).r * 0.6 + texture(noiseMap, flat_ / 2.3 - vec2(0, t * 0.03)).g * 0.4;
  float lap = 0.5 + 0.5 * sin(through * 3.2 - t * 1.3 + fn * 5.0);
  float foam = smoothstep(1.5, 0.05, through) * smoothstep(0.42, 0.62, fn + lap * 0.16) * f2;
  foam += smoothstep(0.20, 0.42, crest + (fn - 0.5) * 0.35) * smoothstep(0.35, 1.2, F.water.y) * smoothstep(0.5, 0.68, fn);
  foam = sat(foam) * F.water.z;
  vec3 c = mirror * fres + spec + body * (1.0 - fres);
  float keep = (1.0 - fres) * dot(absorb, vec3(0.33)) * step(0.001, through);
  c = mix(c, vec3(0.75) * light, foam);
  keep *= 1.0 - foam;
  keep *= mix(1.0, 0.78, smoothstep(0.0, 0.5, through)); // fundo molhado é mais escuro
  // O fundo já traz a névoa dele: a da água entra só na parte que o cobre, senão a margem brilha.
  color = vec4(max(fogged(skyA, skyB, c, rel) - fogged(skyA, skyB, vec3(0), rel) * keep, vec3(0)), 1.0);
  float edge = smoothstep(0.0, 0.12, through);
  keep = mix(1.0, keep, edge);
  color = vec4(color.rgb * mix(0.0, 1.0, edge), 1.0 - keep);
  motion = vec4((now.xy / now.w - old.xy / old.w) * vec2(0.5, -0.5), 0, 1);
}
