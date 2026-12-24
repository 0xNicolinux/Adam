#version 450
// Última passada do 2D: de 10 para 8 bits com um pontilhado menor que um degrau de cor. Desfaz as faixas dos degradês
// e não muda nenhuma cor lisa.
layout(location = 0) in vec4 tint;
layout(location = 1) in vec2 uv;
layout(location = 0) out vec4 color;
layout(set = 2, binding = 0) uniform sampler2D image;

float noise(vec2 p) { return fract(52.9829189 * fract(dot(p, vec2(.06711056, .00583715)))); } // Jimenez, 2014
void main() {
  ivec2 at = ivec2(gl_FragCoord.xy);
  vec3 grain = vec3(noise(vec2(at)), noise(vec2(at) + vec2(47, 17)), noise(vec2(at) + vec2(13, 71))) - .5;
  color = vec4(texelFetch(image, at, 0).rgb + grain * .7 / 255., 1);
}
