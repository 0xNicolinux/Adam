#version 450
#include "comum.glsl"
// SMAA, 3 de 3: mistura.
#include "smaa.glsl"
layout(set = 2, binding = 0) uniform sampler2D colorMap;
layout(set = 2, binding = 1) uniform sampler2D weightMap;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
void main() {
  vec4 o;
  SMAANeighborhoodBlendingVS(uv, o);
  color = vec4(SMAANeighborhoodBlendingPS(uv, o, colorMap, weightMap).rgb, 1);
}
