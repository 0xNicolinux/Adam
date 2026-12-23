#version 450
#include "comum.glsl"
layout(set = 2, binding = 0) uniform sampler2D nowMap;
layout(set = 2, binding = 1) uniform sampler2D oldMap;
layout(set = 2, binding = 2) uniform sampler2D motionMap;
layout(set = 2, binding = 3) uniform sampler2D depthMap;
layout(std140, set = 3, binding = 1) uniform Pass { vec4 p; } P; // peso do quadro novo (1 = sem história), 1 = só acumula
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
vec3 ycc(vec3 c) { return vec3(dot(c, vec3(0.25, 0.5, 0.25)), dot(c, vec3(0.5, 0, -0.5)), dot(c, vec3(-0.25, 0.5, -0.25))); }
vec3 rgb(vec3 c) { float t = c.x - c.z; return vec3(t + c.y, c.x + c.z, t - c.y); }
vec3 squash(vec3 c) { return c / (1.0 + max(c.r, max(c.g, c.b))); }
vec3 unsquash(vec3 c) { return c / max(1.0 - max(c.r, max(c.g, c.b)), 1e-3); }
vec3 history(vec2 q) { // Catmull-Rom em 5 leituras: não borra ao reprojetar
  vec2 s = q * F.size.xy, c = floor(s - 0.5) + 0.5, f = s - c;
  vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f)), w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
  vec2 w2 = f * (0.5 + f * (2.0 - 1.5 * f)), w3 = f * f * (-0.5 + 0.5 * f), w12 = w1 + w2;
  vec2 t0 = (c - 1.0) * F.size.zw, t3 = (c + 2.0) * F.size.zw, t12 = (c + w2 / w12) * F.size.zw;
  vec4 r = vec4(texture(oldMap, vec2(t12.x, t0.y)).rgb, 1) * w12.x * w0.y + vec4(texture(oldMap, vec2(t0.x, t12.y)).rgb, 1) * w0.x * w12.y +
           vec4(texture(oldMap, t12).rgb, 1) * w12.x * w12.y + vec4(texture(oldMap, vec2(t3.x, t12.y)).rgb, 1) * w3.x * w12.y +
           vec4(texture(oldMap, vec2(t12.x, t3.y)).rgb, 1) * w12.x * w3.y;
  return max(r.rgb / r.a, vec3(0));
}
void main() {
  ivec2 p = ivec2(gl_FragCoord.xy), top = ivec2(F.size.xy) - 1;
  if (P.p.y > 0.5) {
    color = vec4(mix(texture(oldMap, uv).rgb, squash(texelFetch(nowMap, p, 0).rgb), P.p.x), 1);
    return;
  }
  vec3 m1 = vec3(0), m2 = vec3(0), here = vec3(0);
  float near = 1e9;
  ivec2 best = p;
  for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) {
    ivec2 q = clamp(p + ivec2(x, y), ivec2(0), top);
    vec3 c = ycc(squash(texelFetch(nowMap, q, 0).rgb));
    m1 += c; m2 += c * c;
    if (x == 0 && y == 0) here = c;
    float d = texelFetch(depthMap, q, 0).r;
    if (d < near) { near = d; best = q; }
  }
  m1 /= 9.0;
  vec3 dev = sqrt(max(m2 / 9.0 - m1 * m1, vec3(0)));
  vec2 v = texelFetch(motionMap, best, 0).rg, q = uv - v;
  if (P.p.x > 0.99 || any(lessThan(q, vec2(0))) || any(greaterThan(q, vec2(1)))) { color = vec4(rgb(here), 1); return; }
  vec3 old = ycc(history(q));
  float speed = length(v * F.size.xy);
  vec3 span = dev * mix(1.35, 0.9, sat(speed / 20.0)) + 1e-4;
  vec3 k = abs((old - m1) / span);
  float out_ = max(k.x, max(k.y, k.z));
  if (out_ > 1.0) old = m1 + (old - m1) / out_;
  color = vec4(max(rgb(mix(old, here, P.p.x + 0.06 * sat(speed / 30.0))), vec3(0)), 1);
}
