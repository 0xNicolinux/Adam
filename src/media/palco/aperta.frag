#version 450
layout(set = 2, binding = 0) uniform sampler2D colorMap;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
// Traz a luz sem limite para 0 a 1, como o temporal guarda a história: assim um brilho forte não domina a borda.
void main() {
  vec3 c = texelFetch(colorMap, ivec2(gl_FragCoord.xy), 0).rgb;
  color = vec4(c / (1.0 + max(c.r, max(c.g, c.b))), 1);
}
