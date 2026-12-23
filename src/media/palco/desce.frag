#version 450
layout(set = 2, binding = 0) uniform sampler2D src;
layout(std140, set = 3, binding = 0) uniform Pass { vec4 p; } P; // 1 = primeira redução
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
vec3 g(vec2 o) { return min(texture(src, uv + o / vec2(textureSize(src, 0))).rgb, vec3(40.0)); }
float k(vec3 c) { return 1.0 / (1.0 + max(c.r, max(c.g, c.b)) * P.p.x); }
void main() { // redução de 13 leituras; na primeira, um pixel estourado não vira pisca-pisca
  vec3 a = g(vec2(-2, -2)), b = g(vec2(0, -2)), c = g(vec2(2, -2)), d = g(vec2(-2, 0)), e = g(vec2(0)), f = g(vec2(2, 0));
  vec3 h = g(vec2(-2, 2)), i = g(vec2(0, 2)), j = g(vec2(2, 2)), l = g(vec2(-1, -1)), m = g(vec2(1, -1)), n = g(vec2(-1, 1)), o = g(vec2(1, 1));
  vec3 q[5] = vec3[]((l + m + n + o) * 0.25, (a + b + d + e) * 0.25, (b + c + e + f) * 0.25, (d + e + h + i) * 0.25, (e + f + i + j) * 0.25);
  float w[5] = float[](0.5, 0.125, 0.125, 0.125, 0.125), s = 0.0;
  vec3 r = vec3(0);
  for (int x = 0; x < 5; ++x) { float y = w[x] * k(q[x]); r += q[x] * y; s += y; }
  color = vec4(r / s, 1);
}
