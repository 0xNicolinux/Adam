#version 450
// Camada de mais precisão que a tela: a luz somada passa de 1 dentro dela e para em 1 aqui.
layout(location = 0) in vec4 tint;
layout(location = 1) in vec2 uv;
layout(location = 0) out vec4 color;
layout(set = 2, binding = 0) uniform sampler2D image;

void main() { color = min(textureLod(image, uv, 0.), vec4(1)) * tint; }
