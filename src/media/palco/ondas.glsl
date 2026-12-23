// Quatro ondas de Gerstner para o corpo do mar; as pequenas ficam na normal.
const vec4 WAVES[5] = vec4[](vec4(0.86, 0.50, 46.0, 0.50), vec4(0.55, -0.83, 27.0, 0.27),
                             vec4(-0.35, 0.94, 15.0, 0.15), vec4(0.98, -0.2, 8.3, 0.085), vec4(0.3, 0.95, 5.1, 0.05));
vec3 swell(vec2 p, float t, float d) {
  vec3 s = vec3(0);
  float amp = F.water.y;
  for (int i = 0; i < 5; ++i) {
    vec4 w = WAVES[i];
    float k = 2.0 * PI / w.z, c = sqrt(9.8 / k), a = amp * w.w * smoothstep(w.z * 30.0, w.z * 6.0, d);
    float f = k * (dot(w.xy, p) - c * t);
    s += vec3(w.x * -sin(f) * 0.7, cos(f), w.y * -sin(f) * 0.7) * a;
  }
  return s;
}
vec2 swellSlope(vec2 p, float t, float d, out float crest) {
  vec2 s = vec2(0);
  crest = 0.0;
  for (int i = 0; i < 5; ++i) {
    vec4 w = WAVES[i];
    float k = 2.0 * PI / w.z, c = sqrt(9.8 / k), a = F.water.y * w.w * smoothstep(w.z * 30.0, w.z * 6.0, d);
    float f = k * (dot(w.xy, p) - c * t);
    s += w.xy * (-sin(f) * k * a);
    crest += cos(f) * a * k;
  }
  return s;
}
