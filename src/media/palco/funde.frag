#version 450
#include "comum.glsl"
// Leva as nuvens, calculadas em meia resolução, para a cena: média de 4×4 vizinhos que apaga a trama
// dos passos, pesada pela profundidade para não vazar no contorno das figuras.
layout(set = 2, binding = 0) uniform sampler2D cloudMap;
layout(set = 2, binding = 1) uniform sampler2D depthMap;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
void main() {
  vec2 size = vec2(textureSize(cloudMap, 0));
  vec2 p = uv * size - 0.5;
  ivec2 base = ivec2(floor(p)), top = ivec2(size) - 1;
  float here = min(texelFetch(depthMap, ivec2(gl_FragCoord.xy), 0).r, 4200.0);
  vec4 sum = vec4(0);
  float total = 0.0;
  for (int y = -1; y <= 2; ++y) for (int x = -1; x <= 2; ++x) {
    ivec2 q = clamp(base + ivec2(x, y), ivec2(0), top);
    vec2 o = vec2(base + ivec2(x, y)) - p;
    float d = min(textureLod(depthMap, (vec2(q) + 0.5) / size, 0.0).r, 4200.0);
    float w = exp(-dot(o, o) * 0.55) * (exp(-abs(d - here) / (here * 0.04 + 0.5)) + 1e-4);
    sum += texelFetch(cloudMap, q, 0) * w;
    total += w;
  }
  color = sum / total;
}
