// Bloco do quadro, iluminação e atmosfera, comuns a todas as passadas do palco.
#ifdef VERT
#define UNI set = 1
#else
#define UNI set = 3
#endif
layout(std140, UNI, binding = 0) uniform Frame {
  mat4 vp;      // mundo relativo à câmera → tela, com o tremido do antisserrilhado
  mat4 vpNow;   // sem o tremido
  mat4 vpOld;   // quadro anterior, sem o tremido (já desconta o movimento da câmera)
  mat4 sunNear; // mundo relativo → mapa de sombra, perto e longe
  mat4 sunFar;
  vec4 eye;    // xyz, tempo
  vec4 right;  // xyz, f/meia largura
  vec4 ahead;  // xyz, f/meia altura
  vec4 lens;   // deslocamento vertical, cos e sen da rolagem, plano próximo
  vec4 size;   // largura, altura e os inversos
  vec4 sun;    // direção até o sol, raio do disco
  vec4 sunColor; // rgb, sombra das nuvens (0 a 1)
  vec4 env;    // giro do céu a, giro do céu b, mistura, força
  vec4 fog;    // densidade, queda com a altura, começo, limite
  vec4 fogColor; // tinta rgb, força do halo do sol
  vec4 wind;   // x, z, força, onde começam as serras do fundo (0 = sem)
  vec4 water;  // altura, ondas, claridade da espuma, existe
  vec4 waterDeep;  // rgb, rugosidade
  vec4 waterClear; // absorção rgb por unidade, —
  vec4 cloud;  // base, topo, cobertura, densidade
  vec4 cloudColor; // rgb, escala
  vec4 bounce; // luz rebatida do chão, umidade
  vec4 detail; // lado do mapa de sombra, amostras dele (0 = sem sombra), passos das nuvens e do redemoinho
  vec4 misc;   // quadro, 1 = passada do reflexo, exposição, brilho próprio
  vec4 sight;  // o que a câmera segue, relativo a ela, e o raio em volta em que as malhas se abrem (0 = não abrem)
  vec4 jitter; // tremido em pixels (y para baixo), ajuste do nível das texturas, passos da busca de penumbra (0 = sombra simples)
  vec4 sh[9];
} F;

const float PI = 3.14159265;
float sat(float x) { return clamp(x, 0.0, 1.0); }
float lum(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }
float hash12(vec2 p) {
  vec3 q = fract(vec3(p.xyx) * 0.1031);
  q += dot(q, q.yzx + 33.33);
  return fract((q.x + q.y) * q.z);
}
// Ruído de gradiente entrelaçado: muda a cada quadro e o acúmulo temporal o dissolve.
float ign(vec2 p) {
  p += 5.588238 * mod(F.misc.x, 64.0);
  return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715))));
}
vec2 uvSky(vec3 d, float yaw) {
  return vec2(fract(atan(d.x, -d.z) / (2.0 * PI) + 0.5 + yaw), acos(clamp(d.y, -1.0, 1.0)) / PI);
}
// Tela (0 a 1, y para baixo) e distância → posição relativa à câmera.
vec3 fromScreen(vec2 uv, float d) {
  vec2 n = vec2(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0);
  float aspect = F.size.x * F.size.w;
  n.x *= aspect;
  n = vec2(n.x * F.lens.y + n.y * F.lens.z, -n.x * F.lens.z + n.y * F.lens.y);
  n.x /= aspect;
  return F.ahead.xyz * d + F.right.xyz * (n.x * d / F.right.w) +
         vec3(0, 1, 0) * ((n.y - F.lens.x) * d / F.ahead.w);
}
float distOf(float z) { return F.lens.w / max(z, 1e-7); }
