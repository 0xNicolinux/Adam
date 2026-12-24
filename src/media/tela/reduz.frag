#version 450
// Imagem desenhada menor que o arquivo. A filtragem comum lê 4 pixels e pula os outros, e o resto cintila quando a
// imagem anda; aqui 4 amostras espalhadas pelo pixel da tela leem cópias já reduzidas.
layout(location = 0) in vec4 tint;
layout(location = 1) in vec2 uv;
layout(location = 0) out vec4 color;
layout(set = 2, binding = 0) uniform sampler2D image;
layout(set = 3, binding = 0) uniform U { vec4 area; }; // o recorte pedido, em pixels: x0, y0, x1, y1

vec4 tap(vec2 at, int level) { // o recorte limita a leitura: o vizinho na folha não vaza
  float k = 1. / float(1 << level);
  ivec2 size = textureSize(image, level);
  ivec2 low = ivec2(floor(area.xy * k)), high = max(low, min(size, ivec2(ceil(area.zw * k))) - 1);
  vec2 p = at / vec2(textureSize(image, 0)) * vec2(size) - .5;
  ivec2 c = ivec2(floor(p));
  vec2 f = p - vec2(c);
  vec4 a = texelFetch(image, clamp(c, low, high), level), b = texelFetch(image, clamp(c + ivec2(1, 0), low, high), level);
  vec4 d = texelFetch(image, clamp(c + ivec2(0, 1), low, high), level), e = texelFetch(image, clamp(c + 1, low, high), level);
  return mix(mix(a, b, f.x), mix(d, e, f.x), f.y);
}
void main() {
  vec2 at = uv * vec2(textureSize(image, 0)), dx = dFdx(at), dy = dFdy(at);
  float step = max(1e-4, sqrt(max(dot(dx, dx), dot(dy, dy))));
  float level = clamp(log2(step) - 1., 0., float(textureQueryLevels(image) - 1));
  float spread = clamp(step - 1., 0., 1.); // perto do tamanho natural, nada muda
  const vec2 spots[4] = vec2[](vec2(-.125, -.375), vec2(.375, -.125), vec2(-.375, .125), vec2(.125, .375));
  vec4 sum = vec4(0);
  int low = int(level);
  float part = level - float(low);
  for (int n = 0; n < 4; ++n) {
    vec2 p = at + (dx * spots[n].x + dy * spots[n].y) * spread;
    vec4 c = tap(p, low);
    if (part > 0.)
      c = mix(c, tap(p, low + 1), part);
    sum += c;
  }
  color = sum * .25 * tint;
}
