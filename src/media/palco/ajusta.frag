#version 450
#include "comum.glsl"
// Muda o tamanho da cena pronta: Lanczos de dois lóbulos, preso aos vizinhos para não criar halo. Ao reduzir, o
// filtro cresce junto e nenhum pixel da cena fica de fora.
layout(set = 2, binding = 0) uniform sampler2D colorMap;
layout(std140, set = 3, binding = 1) uniform Pass { vec4 size; } P; // saída e inversos
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
float kernel(float x) {
  x = abs(x);
  if (x < 1e-4) return 1.0;
  if (x >= 2.0) return 0.0;
  return 2.0 * sin(PI * x) * sin(PI * x * 0.5) / (PI * PI * x * x);
}
void main() {
  vec2 from = vec2(textureSize(colorMap, 0)), at = uv * from - 0.5, k = max(from * P.size.zw, vec2(1));
  ivec2 lo = ivec2(ceil(at - 2.0 * k)), hi = ivec2(floor(at + 2.0 * k)), top = ivec2(from) - 1;
  vec3 s = vec3(0), low = vec3(1e9), high = vec3(-1e9);
  float total = 0.0;
  for (int y = lo.y; y <= hi.y; ++y) for (int x = lo.x; x <= hi.x; ++x) {
    vec2 o = (vec2(x, y) - at) / k;
    float w = kernel(o.x) * kernel(o.y);
    vec3 c = texelFetch(colorMap, clamp(ivec2(x, y), ivec2(0), top), 0).rgb;
    s += c * w; total += w;
    if (max(abs(o.x), abs(o.y)) <= 1.0) { low = min(low, c); high = max(high, c); }
  }
  color = vec4(clamp(s / total, low, high), 1);
}
