#version 450
// Filtra o HDRI para cada nível de rugosidade, por amostragem de importância do GGX.
layout(set = 2, binding = 0) uniform sampler2D src;
layout(std140, set = 3, binding = 0) uniform Pass { vec4 p; } P;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
const float PI = 3.14159265;
vec3 dirOf(vec2 q) { float a = (q.x - 0.5) * 2.0 * PI, t = q.y * PI; return vec3(sin(a) * sin(t), cos(t), -cos(a) * sin(t)); }
vec2 uvOf(vec3 d) { return vec2(atan(d.x, -d.z) / (2.0 * PI) + 0.5, acos(clamp(d.y, -1.0, 1.0)) / PI); }
void main() {
  vec3 n = dirOf(uv);
  if (P.p.x < 0.001) { color = vec4(min(textureLod(src, uv, 0.0).rgb, vec3(24.0)), 1); return; }
  vec3 t = normalize(cross(abs(n.y) < 0.99 ? vec3(0, 1, 0) : vec3(1, 0, 0), n)), b = cross(n, t);
  float a = P.p.x * P.p.x, w = 0.0;
  vec3 s = vec3(0);
  const int N = 256;
  for (int i = 0; i < N; ++i) {
    float u = (float(i) + 0.5) / float(N), r = fract(float(i) * 0.6180339887);
    float ct = sqrt((1.0 - u) / (1.0 + (a * a - 1.0) * u)), st = sqrt(1.0 - ct * ct), ph = 2.0 * PI * r;
    vec3 h = t * st * cos(ph) + b * st * sin(ph) + n * ct, l = reflect(-n, h);
    float nl = dot(n, l);
    if (nl <= 0.0) continue;
    float d = a * a / (PI * pow(ct * ct * (a * a - 1.0) + 1.0, 2.0)), pdf = d / 4.0 + 1e-4;
    vec2 sz = vec2(textureSize(src, 0));
    float lod = 0.5 * log2(1.0 / (float(N) * pdf) / (4.0 * PI / (sz.x * sz.y))) + 1.0;
    s += min(textureLod(src, uvOf(l), max(lod, 0.0)).rgb, vec3(24.0)) * nl; w += nl;
  }
  color = vec4(s / max(w, 1e-4), 1);
}
