#version 450
#include "comum.glsl"
layout(set = 2, binding = 0) uniform sampler2D depthMap;
layout(set = 2, binding = 1) uniform sampler3D shape;
layout(set = 2, binding = 2) uniform sampler2D noiseMap;
layout(set = 2, binding = 3) uniform sampler2D skyA;
layout(set = 2, binding = 4) uniform sampler2D skyB;
#include "luz.glsl"
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
// Nuvens de verdade, percorridas em passos: dá para voar por dentro.
float density(vec3 w, float fine) { // fine: 1 perto, 0 longe; some aos poucos, para não riscar o céu na troca
  float h = (w.y - F.cloud.x) / (F.cloud.y - F.cloud.x);
  if (h <= 0.0 || h >= 1.0) return 0.0;
  float s = F.cloudColor.w;
  vec3 drift = vec3(F.wind.x, 0, F.wind.y) * F.eye.w * 1.4;
  vec2 g = (w.xz + drift.xz) / (900.0 * s);
  float cover = textureLod(noiseMap, g, 0.0).r * 0.6 + textureLod(noiseMap, g * 2.7 + 0.31, 0.0).g * 0.4;
  cover = sat((cover - (1.0 - F.cloud.z)) / 0.32);
  if (cover <= 0.0) return 0.0;
  float round_ = smoothstep(0.0, 0.12, h) * smoothstep(1.0, 0.25 + 0.55 * cover, h);
  float base = textureLod(shape, (w + drift).xzy / (150.0 * s) , 0.0).r;
  float k = sat(base * 1.25 - (1.0 - cover * round_) * 0.98);
  if (fine > 0.0 && k > 0.0) {
    float e = textureLod(shape, (w + drift * 1.4).xzy / (31.0 * s), 0.0).g;
    k = sat(k - mix(0.55, 1.0 - e, fine) * 0.32 * (1.0 - k));
  }
  return k * F.cloud.w;
}
float phase(float m, float g) { return (1.0 - g * g) / (4.0 * PI * pow(1.0 + g * g - 2.0 * g * m, 1.5)); }
void main() {
  color = vec4(0);
  if (F.cloud.w <= 0.0) return;
  vec3 dir = normalize(fromScreen(uv, 1.0));
  float scene = texture(depthMap, uv).r / max(dot(dir, F.ahead.xyz), 0.05);
  float t0 = 1.0, t1 = min(scene, 4200.0);
  if (abs(dir.y) > 1e-4) {
    float a = (F.cloud.x - F.eye.y) / dir.y, b = (F.cloud.y - F.eye.y) / dir.y;
    t0 = max(t0, min(a, b)); t1 = min(t1, max(a, b));
  } else if (F.eye.y < F.cloud.x || F.eye.y > F.cloud.y) return;
  if (t0 >= t1) return;
  // Razão áurea no tempo: os quadros vizinhos preenchem o passo por igual.
  float jitter = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))) + 0.61803399 * mod(F.misc.x, 256.0)), m = dot(dir, F.sun.xyz);
  float ph = mix(phase(m, 0.72), phase(m, -0.18), 0.55);
  vec3 sum = vec3(0);
  float T = 1.0, t = t0, seen = 0.0, wsum = 0.0;
  // Passos que crescem com a distância.
  int N = int(F.detail.z);
  float ratio = pow(max(t1 / max(t0, 4.0), 1.001), 1.0 / float(N));
  float lin = (t1 - t0) / float(N);
  for (int i = 0; i < N && T > 0.02; ++i) {
    float u = (float(i) + jitter) / float(N);
    float next = t0 < 4.0 || t1 / t0 > 1.5 ? max(t0, 4.0) * pow(t1 / max(t0, 4.0), u) : t0 + (t1 - t0) * u;
    float dt = t0 < 4.0 || t1 / t0 > 1.5 ? next * (ratio - 1.0) : lin;
    vec3 w = F.eye.xyz + dir * next;
    float k = density(w, 1.0 - smoothstep(500.0, 1100.0, next));
    if (k > 0.002) {
      float od = 0.0, step_ = 5.0 * F.cloudColor.w;
      for (int j = 0; j < 5; ++j) { od += density(w + F.sun.xyz * step_ * (float(j) + 0.5) * (1.0 + 0.5 * float(j)), 0.0) * step_ * (1.0 + 0.5 * float(j)); }
      float h = sat((w.y - F.cloud.x) / (F.cloud.y - F.cloud.x));
      // Vários espalhamentos aproximados por oitavas (Wrenninge).
      float lit = exp(-od) * ph * 4.0 + exp(-od * 0.35) * 0.42 * mix(ph, 0.08, 0.5) * 4.0 + exp(-od * 0.1) * 0.10;
      lit *= mix(1.0, 1.0 - exp(-k * 14.0), 0.45);
      vec3 s = F.sunColor.rgb * lit * 0.62 + skyDiffuse(vec3(0, mix(0.1, 1.0, h), 0)) * mix(0.20, 1.0, h * h);
      s *= F.cloudColor.rgb;
      float a = 1.0 - exp(-k * dt);
      sum += T * a * s;
      seen += T * a * next; wsum += T * a;
      T *= 1.0 - a;
    }
  }
  float a = 1.0 - T;
  if (a < 0.003) return;
  vec3 c = fogged(skyA, skyB, sum / a, dir * (seen / max(wsum, 1e-4)));
  color = vec4(c * a, a) * (1.0 - smoothstep(3000.0, 4200.0, seen / max(wsum, 1e-4)));
}
