#version 450
#include "comum.glsl"
// SMAA, 1 de 3: acha as bordas. A comparação é em raiz quadrada, perto de como o olho vê.
#define SMAASamplePoint(tex, coord) sqrt(textureLod(tex, coord, 0.0))
#include "smaa.glsl"
layout(set = 2, binding = 0) uniform sampler2D colorMap;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec2 color;
void main() {
  vec4 o[3];
  SMAAEdgeDetectionVS(uv, o);
  color = SMAALumaEdgeDetectionPS(uv, o, colorMap);
}
