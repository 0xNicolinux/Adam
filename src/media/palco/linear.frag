#version 450
#include "comum.glsl"
layout(set = 2, binding = 0) uniform sampler2D depthMap;
layout(location = 0) in vec2 uv;
layout(location = 0) out float d;
void main() { d = min(distOf(texelFetch(depthMap, ivec2(gl_FragCoord.xy), 0).r), 60000.0); }
