#version 450
#include "comum.glsl"
// SMAA, 2 de 3: reconhece a forma de cada borda e diz quanto misturar com o vizinho.
#include "smaa.glsl"
layout(set = 2, binding = 0) uniform sampler2D edgeMap;
layout(set = 2, binding = 1) uniform sampler2D areaMap;
layout(set = 2, binding = 2) uniform sampler2D searchMap;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
void main() {
  vec2 pixel;
  vec4 o[3];
  SMAABlendingWeightCalculationVS(uv, pixel, o);
  color = SMAABlendingWeightCalculationPS(uv, pixel, o, edgeMap, areaMap, searchMap, vec4(0));
}
