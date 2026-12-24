#version 450
// Volta do desfoque ao tamanho da tela com uma curva cúbica: a bilinear deixaria quadrados à vista.
layout(location = 0) in vec4 tint;
layout(location = 1) in vec2 uv;
layout(location = 0) out vec4 color;
layout(set = 2, binding = 0) uniform sampler2D image;

void main() {
  vec2 size = vec2(textureSize(image, 0)), p = uv * size - .5, f = fract(p), c = p - f, g = 1. - f;
  vec2 w0 = g * g * g / 6., w1 = 2. / 3. - f * f * (2. - f) / 2., w3 = f * f * f / 6., w2 = 1. - w0 - w1 - w3;
  vec2 s0 = w0 + w1, s1 = w2 + w3, a = (c - .5 + w1 / s0) / size, b = (c + 1.5 + w3 / s1) / size;
  color = s0.y * (s0.x * textureLod(image, a, 0.) + s1.x * textureLod(image, vec2(b.x, a.y), 0.))
        + s1.y * (s0.x * textureLod(image, vec2(a.x, b.y), 0.) + s1.x * textureLod(image, b, 0.));
}
