#version 450
// Profundidade das malhas, já com o recorte em volta de quem a câmera segue.
#include "comum.glsl"
#include "recorte.glsl"
layout(location = 0) in vec3 rel;
void main() {
  if (openAt(rel, gl_FragCoord.xy)) discard;
}
