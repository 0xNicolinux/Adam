// Nove ondas de Gerstner abertas em leque em torno do vento: cristas curtas, que se cruzam e somem.
// As ondulações menores ficam na normal.
const vec4 WAVES[9] = vec4[](vec4(0.951, 0.309, 61.0, 0.300), vec4(0.857, -0.515, 47.0, 0.260), vec4(0.616, 0.788, 35.0, 0.200), vec4(0.990, -0.139, 27.0, 0.155), vec4(0.454, -0.891, 19.5, 0.115), vec4(0.829, 0.559, 14.3, 0.085), vec4(0.208, 0.978, 10.7, 0.062), vec4(0.743, -0.669, 7.9, 0.045), vec4(0.978, 0.208, 5.6, 0.032));
// Entorta o plano devagar, para nenhuma crista atravessar a tela em linha reta.
vec2 warp(vec2 p) {
  return p + vec2(sin(p.y * 0.031 + 1.3) * 7.0 + sin(p.x * 0.017 - p.y * 0.012) * 9.0,
                  sin(p.x * 0.027 + 0.4) * 8.0 + sin(p.y * 0.019 + p.x * 0.011) * 7.0);
}
vec3 swell(vec2 p, float t, float d) {
  vec3 s = vec3(0);
  float amp = F.water.y;
  vec2 q = warp(p);
  for (int i = 0; i < 9; ++i) {
    vec4 w = WAVES[i];
    float k = 2.0 * PI / w.z, c = sqrt(9.8 / k), a = amp * w.w * smoothstep(w.z * 30.0, w.z * 6.0, d);
    float f = k * (dot(w.xy, q) - c * t);
    s += vec3(w.x * -sin(f) * 0.7, cos(f), w.y * -sin(f) * 0.7) * a;
  }
  return s;
}
vec2 swellSlope(vec2 p, float t, float d, out float crest) {
  vec2 s = vec2(0);
  crest = 0.0;
  vec2 q = warp(p);
  for (int i = 0; i < 9; ++i) {
    vec4 w = WAVES[i];
    float k = 2.0 * PI / w.z, c = sqrt(9.8 / k), a = F.water.y * w.w * smoothstep(w.z * 30.0, w.z * 6.0, d);
    float f = k * (dot(w.xy, q) - c * t);
    s += w.xy * (-sin(f) * k * a);
    crest += cos(f) * a * k;
  }
  return s;
}
