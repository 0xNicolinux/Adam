#version 450
#include "comum.glsl"
layout(set = 2, binding = 0) uniform sampler2D colorMap;
layout(set = 2, binding = 1) uniform sampler2D bloomMap;
layout(set = 2, binding = 2) uniform sampler2D depthMap;
layout(std140, set = 3, binding = 1) uniform Pass { vec4 p; vec4 grade; vec4 shadowTint; vec4 lightTint; vec4 focus; } P;
// p: bloom, feixes de sol, grão, vinheta · grade: saturação, contraste, nitidez, — · focus: distância, desfoque
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
vec3 agx(vec3 c) { // AgX, no ajuste polinomial de Benjamin Wrensch (MIT)
  const mat3 in_ = mat3(0.842479062253094, 0.0423282422610123, 0.0423756549057051, 0.0784335999999992, 0.878468636469772, 0.0784336, 0.0792237451477643, 0.0791661274605434, 0.879142973793104);
  c = clamp((log2(max(in_ * c, vec3(1e-10))) + 12.47393) / (4.026069 + 12.47393), 0.0, 1.0);
  vec3 x2 = c * c, x4 = x2 * x2;
  return 15.5 * x4 * x2 - 40.14 * x4 * c + 31.96 * x4 - 6.868 * x2 * c + 0.4298 * x2 + 0.1191 * c - 0.00232;
}
vec3 agxOut(vec3 c) {
  const mat3 o = mat3(1.19687900512017, -0.0528968517574562, -0.0529716355144438, -0.0980208811401368, 1.15190312990417, -0.0980434501171241, -0.0990297440797205, -0.0989611768448433, 1.15107367264116);
  return o * c; // já em curva de tela (gama 2.2)
}
vec3 look(vec2 q) { return texture(colorMap, q).rgb; }
void main() {
  vec2 px = F.size.zw;
  vec3 c = look(uv);
  float d = texture(depthMap, uv).r;
  // Primeiro plano muito perto perde o foco, como numa lente de verdade.
  float blur = P.focus.y * smoothstep(P.focus.x, P.focus.x * 0.35, d);
  if (blur > 0.02) {
    vec3 s = c; float w = 1.0, t = ign(gl_FragCoord.xy) * 6.28;
    for (int i = 0; i < 16; ++i) {
      float r = sqrt((float(i) + 0.5) / 16.0) * blur * 7.0 * F.size.y / 1080.0, a = float(i) * 2.399963 + t;
      s += look(uv + vec2(cos(a), sin(a)) * r * px); w += 1.0;
    }
    c = s / w;
  } else { // nitidez adaptada ao contraste (na linha do CAS, da AMD)
    vec3 a = look(uv + vec2(0, -px.y)), b = look(uv + vec2(-px.x, 0)), e = look(uv + vec2(px.x, 0)), g = look(uv + vec2(0, px.y));
    vec3 lo = min(c, min(min(a, b), min(e, g))), hi = max(c, max(max(a, b), max(e, g)));
    vec3 k = sqrt(clamp(min(lo, 2.0 - hi) / max(hi, 1e-4), 0.0, 1.0)) * -mix(0.0, 0.2, P.grade.z);
    float kk = k.g;
    c = max((c + (a + b + e + g) * kk) / (1.0 + 4.0 * kk), vec3(0));
  }
  c = mix(c, texture(bloomMap, uv).rgb, P.p.x);
  // Feixes: do pixel até o sol, somando o que é céu aberto.
  if (P.p.y > 0.0) {
    vec4 s = F.vpNow * vec4(F.sun.xyz * 5000.0, 1);
    if (s.w > 0.0) {
      vec2 q = vec2(s.x / s.w * 0.5 + 0.5, 0.5 - s.y / s.w * 0.5);
      vec2 dir = (q - uv) / 24.0;
      float t = ign(gl_FragCoord.xy), sum = 0.0;
      for (int i = 0; i < 24; ++i) { vec2 r = uv + dir * (float(i) + t); sum += (any(lessThan(r, vec2(0))) || any(greaterThan(r, vec2(1)))) ? 0.35 : step(2500.0, texture(depthMap, r).r); }
      vec3 vdir = normalize(fromScreen(uv, 1.0));
      c += F.sunColor.rgb * P.p.y * (sum / 24.0) * pow(max(dot(vdir, F.sun.xyz), 0.0), 10.0) * 0.05;
    }
  }
  c *= F.misc.z;
  vec2 q = uv - 0.5;
  c *= 1.0 - P.p.w * smoothstep(0.25, 0.95, length(q * vec2(1.15, 1.0)) * 1.25);
  c = agx(c);
  // Gradação na curva: potência (contraste) e saturação, depois tinta separada de sombras e luzes.
  c = pow(max(c, vec3(0)), vec3(P.grade.y));
  float l = lum(c);
  c = max(l + (c - l) * P.grade.x, vec3(0));
  c *= mix(P.shadowTint.rgb, P.lightTint.rgb, smoothstep(0.0, 0.85, l));
  c = clamp(agxOut(max(c, vec3(0))), 0.0, 1.0);
  float g = hash12(gl_FragCoord.xy + fract(F.misc.x * 0.618) * 311.0) - 0.5;
  c += g * (P.p.z * (1.0 - abs(lum(c) - 0.4)) + 1.0 / 255.0);
  color = vec4(clamp(c, 0.0, 1.0), 1);
}
