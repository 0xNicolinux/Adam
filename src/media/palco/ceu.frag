#version 450
#include "comum.glsl"
layout(set = 2, binding = 0) uniform sampler2D photoA; // recorte nítido do céu
layout(set = 2, binding = 1) uniform sampler2D photoB;
layout(set = 2, binding = 2) uniform sampler2D skyA;
layout(set = 2, binding = 3) uniform sampler2D skyB;
#include "luz.glsl"
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
layout(location = 1) out vec4 motion;
layout(std140, set = 3, binding = 1) uniform Pass { vec4 a; vec4 b; vec4 top; } P; // recortes: centro u, meia largura (voltas), topo, base (0 a 1)
vec3 photo(sampler2D crop, sampler2D full, vec4 r, float yaw, float peak, vec3 d) {
  vec2 q = uvSky(d, yaw);
  vec3 c = textureLod(full, q, 0.0).rgb;
  float x = fract(q.x - r.x + 0.5) - 0.5;
  vec2 k = vec2(x / r.y * 0.5 + 0.5, (q.y - r.z) / (r.w - r.z));
  float in_ = smoothstep(0.5, 0.47, abs(k.x - 0.5)) * smoothstep(1.0, 0.94, k.y) * step(0.0, k.y);
  if (in_ > 0.0) {
    vec3 s = textureLod(crop, clamp(k, vec2(0.001), vec2(0.999)), 0.0).rgb;
    c = mix(c, s * s * peak, in_); // guardado em raiz quadrada
  }
  return c;
}
void main() {
  vec3 rel = fromScreen(uv, 1.0), d = normalize(rel);
  vec3 up = normalize(vec3(d.x, max(d.y, 0.004), d.z));
  vec3 c = photo(photoA, skyA, P.a, F.env.x, P.top.x, up);
  if (F.env.z > 0.001) c = mix(c, photo(photoB, skyB, P.b, F.env.y, P.top.y, up), F.env.z);
  c *= F.env.w;
  float m = dot(d, F.sun.xyz);
  float disc = smoothstep(cos(F.sun.w * 1.15), cos(F.sun.w), m);
  c += F.sunColor.rgb * disc * 6.0 * F.misc.w;
  c += F.sunColor.rgb * F.fogColor.w * (0.02 * pow(max(m, 0.0), 24.0) + 0.10 * pow(max(m, 0.0), 420.0));
  // Bruma no horizonte, com a mesma conta das montanhas.
  vec3 hazy = fogged(skyA, skyB, c, d * 2600.0);
  c = mix(c, hazy, smoothstep(0.30, 0.0, d.y));
  color = vec4(c, 1);
  vec4 now = F.vpNow * vec4(d * 5000.0, 1), old = F.vpOld * vec4(d * 5000.0, 1);
  motion = vec4((now.xy / now.w - old.xy / old.w) * vec2(0.5, -0.5), 0, 1);
}
