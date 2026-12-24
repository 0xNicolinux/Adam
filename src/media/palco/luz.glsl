// Iluminação física: sol em GGX, céu de HDRI em harmônicos (difuso) e em mapa filtrado (especular).
vec3 skyDiffuse(vec3 n) {
  vec3 r = F.sh[0].rgb * 0.282095 + F.sh[1].rgb * 0.488603 * n.y + F.sh[2].rgb * 0.488603 * n.z +
           F.sh[3].rgb * 0.488603 * n.x + F.sh[4].rgb * 1.092548 * n.x * n.y +
           F.sh[5].rgb * 1.092548 * n.y * n.z + F.sh[6].rgb * 0.315392 * (3.0 * n.z * n.z - 1.0) +
           F.sh[7].rgb * 1.092548 * n.x * n.z + F.sh[8].rgb * 0.546274 * (n.x * n.x - n.y * n.y);
  return max(r, vec3(0)) + F.bounce.rgb * sat(0.5 - 0.5 * n.y);
}
vec3 skyMirror(sampler2D a, sampler2D b, vec3 d, float rough) {
  float lod = sqrt(rough) * 6.0;
  vec3 c = textureLod(a, uvSky(d, F.env.x), lod).rgb;
  if (F.env.z > 0.001) c = mix(c, textureLod(b, uvSky(d, F.env.y), lod).rgb, F.env.z);
  return c * F.env.w;
}
vec3 envBrdf(vec3 f0, float rough, float nv) { // ajuste analítico de Karis
  vec4 r = rough * vec4(-1, -0.0275, -0.572, 0.022) + vec4(1, 0.0425, 1.04, -0.04);
  float a = min(r.x * r.x, exp2(-9.28 * nv)) * r.x + r.y;
  vec2 ab = vec2(-1.04, 1.04) * a + r.zw;
  return f0 * ab.x + ab.y;
}
float ggx(float nh, float a) {
  float d = (nh * a - nh) * nh + 1.0;
  return a / (PI * d * d);
}
vec3 sunLight(vec3 n, vec3 v, vec3 albedo, vec3 f0, float rough, float through) {
  vec3 l = F.sun.xyz, h = normalize(v + l);
  float nl = dot(n, l), nv = abs(dot(n, v)) + 1e-4, nh = sat(dot(n, h)), lh = sat(dot(l, h));
  float a = max(rough * rough, 0.002), a2 = a * a;
  float vis = 0.5 / (sat(nl) * sqrt(nv * nv * (1.0 - a2) + a2) + nv * sqrt(sat(nl) * sat(nl) * (1.0 - a2) + a2) + 1e-5);
  vec3 fr = f0 + (1.0 - f0) * pow(1.0 - lh, 5.0);
  vec3 c = ((1.0 - fr) * albedo / PI + fr * vis * ggx(nh, a2)) * sat(nl);
  // Folhas e lona: a luz atravessa e sai mais saturada do outro lado.
  if (through > 0.0) {
    float back = sat(-nl * 0.7 + 0.3), view = pow(sat(dot(v, -l)), 4.0);
    c += through * albedo * sqrt(albedo) * (back * 0.55 + view * 0.9) / PI * 1.6;
  }
  return c * F.sunColor.rgb;
}
vec3 fogged(sampler2D a, sampler2D b, vec3 c, vec3 rel) {
  float dist = length(rel);
  vec3 dir = rel / max(dist, 1e-3);
  float d = max(dist - F.fog.z, 0.0);
  // Névoa que rareia com a altura, integrada ao longo do raio.
  float k = F.fog.y, y0 = max(F.eye.y, 0.0), dy = dir.y * d * k;
  float layer = exp(-y0 * k) * (abs(dy) > 1e-3 ? (1.0 - exp(-dy)) / dy : 1.0);
  float amount = min(1.0 - exp(-F.fog.x * d * layer), F.fog.w);
  vec3 low = normalize(vec3(dir.x, max(dir.y, 0.03) , dir.z));
  vec3 air = skyMirror(a, b, low, 0.5) * F.fogColor.rgb;
  float m = max(dot(dir, F.sun.xyz), 0.0);
  air += F.sunColor.rgb * F.fogColor.w * (0.035 * pow(m, 6.0) + 0.09 * pow(m, 48.0));
  return mix(c, air, amount);
}
float cloudShade(sampler2D noise, vec3 world) {
  if (F.sunColor.w <= 0.0) return 1.0;
  vec2 p = (world.xz + F.sun.xz / max(F.sun.y, 0.25) * (180.0 - world.y) + F.wind.xy * F.eye.w * 3.0);
  float n = texture(noise, p / 1500.0).r * 0.65 + texture(noise, p / 520.0).g * 0.35;
  return 1.0 - F.sunColor.w * smoothstep(0.46, 0.62, n);
}
// Relevo menor que um pixel faz o brilho do sol cintilar: o que a normal varia entre vizinhos volta como rugosidade
// (Tokuyoshi e Kaplanyan).
float calmRough(vec3 n, float rough) {
  vec3 x = dFdx(n), y = dFdy(n);
  float a = rough * rough;
  return sqrt(sqrt(sat(a * a + min(0.5 * (dot(x, x) + dot(y, y)), 0.18))));
}
// Uma faixa do mapa. half_: 0 perto, 0,5 longe. q: ponto no espaço do sol. tall: unidades de mundo entre z 0 e 1; wide: meia largura.
float shadowPart(sampler2DShadow map, sampler2D raw, vec3 q, float half_, float soft, float t, float tall, float wide) {
  vec2 uv = vec2(q.x * 0.25 + 0.25 + half_, 0.5 - q.y * 0.5), texel = vec2(0.5, 1.0) / F.detail.x, r = texel * soft * 2.2;
  int taps = int(F.detail.y), look = int(F.jitter.w);
  vec2 lo = vec2(half_, 0) + texel, hi = vec2(half_ + 0.5, 1) - texel; // sem ler a faixa vizinha
  if (look > 0) {
    // Penumbra: quem está longe do que faz a sombra recebe um contorno mais largo, na medida do disco do sol.
    float sun = max(F.sun.w, 0.0047) * 1.6;
    vec2 world = vec2(0.25, 0.5) / wide; // mundo → mapa
    vec2 search = max(world * sun * 45.0, r);
    float sum = 0.0, n = 0.0;
    for (int i = 0; i < look; ++i) {
      float k = sqrt((float(i) + 0.5) / float(look)), a = float(i) * 2.399963 + t;
      float z = textureLod(raw, clamp(uv + vec2(cos(a), sin(a)) * k * search, lo, hi), 0.0).r;
      if (z < q.z - 0.0004) { sum += z; n += 1.0; }
    }
    if (n < 0.5) return 1.0;
    r = clamp(world * sun * (q.z - sum / n) * tall, texel * soft * 1.4, search);
  }
  float s = 0.0;
  for (int i = 0; i < taps; ++i) { // disco de Vogel
    float k = sqrt((float(i) + 0.5) / float(taps)), a = float(i) * 2.399963 + t;
    s += texture(map, vec3(clamp(uv + vec2(cos(a), sin(a)) * k * r, lo, hi), q.z - 0.0004));
  }
  return s / float(taps);
}
float shadowMap(sampler2DShadow map, sampler2D raw, vec3 rel, vec3 n, float bias, vec2 px) {
  if (F.detail.y < 0.5) return 1.0;
  float t = ign(px) * 6.2831853;
  vec4 a = F.sunNear * vec4(rel + n * bias, 1), b = F.sunFar * vec4(rel + n * bias * 3.0, 1);
  // As faixas se trocam aos poucos, com o sorteio de cada pixel: não há linha no chão.
  float edge = max(abs(a.x), abs(a.y));
  vec2 wide = 1.0 / vec2(length(vec3(F.sunNear[0].x, F.sunNear[1].x, F.sunNear[2].x)), length(vec3(F.sunFar[0].x, F.sunFar[1].x, F.sunFar[2].x)));
  if (edge < 0.97 - 0.14 * fract(t * 1.7) && a.z > 0.0 && a.z < 1.0) return shadowPart(map, raw, a.xyz, 0.0, 1.6, t, wide.x * 8.0 + 400.0, wide.x);
  float out_ = max(abs(b.x), abs(b.y));
  if (out_ > 0.98 || b.z < 0.0 || b.z > 1.0) return 1.0;
  return mix(shadowPart(map, raw, b.xyz, 0.5, 1.0, t, wide.y * 8.0 + 400.0, wide.y), 1.0, smoothstep(0.8, 0.98, out_));
}
