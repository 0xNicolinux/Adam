#version 450
#define VERT
#include "comum.glsl"
// Figuras voltadas para a câmera (ou para o sol, no mapa de sombra), uma por instância.
struct Card { vec4 at, rect, uv, tint, vel, kind, base, stripe; };
layout(std430, set = 0, binding = 0) readonly buffer Loose { Card loose[]; }; // só deste quadro
layout(std430, set = 0, binding = 1) readonly buffer Stock { Card stock[]; }; // guardadas na placa
layout(std430, set = 0, binding = 2) readonly buffer Order { uint order[]; };
layout(std140, set = 1, binding = 1) uniform Pass { vec4 part; } P; // x: primeiro, y: 0 cena 1/2 sombra perto/longe, z: tamanho da folha na placa em relação ao original
layout(location = 0) out vec2 uv; // em pixels da folha
layout(location = 1) out vec3 rel;
layout(location = 2) flat out uint id;
layout(location = 3) out vec4 now;
layout(location = 4) out vec4 old;
layout(location = 5) out vec2 turn;
layout(location = 6) out vec2 local;
const vec2 Q[6] = vec2[](vec2(0, 0), vec2(1, 0), vec2(1, 1), vec2(0, 0), vec2(1, 1), vec2(0, 1));
void main() {
  id = order[uint(P.part.x) + gl_InstanceIndex];
  Card k = id < 65536u ? stock[id] : loose[id - 65536u];
  vec2 q = Q[gl_VertexIndex % 6];
  float s = sin(k.at.w), co = cos(k.at.w);
  turn = vec2(co, s);
  vec3 r = F.right.xyz, up = vec3(0, 1, 0);
  if (P.part.y > 0.5) r = normalize(vec3(F.sun.z, 0, -F.sun.x) * (dot(vec3(F.sun.z, 0, -F.sun.x), r) < 0.0 ? -1.0 : 1.0) + r * 0.15);
  vec3 a = k.at.xyz - F.eye.xyz;
  vec3 back;
  uv = mix(k.uv.xy, k.uv.zw, vec2(q.x, 1.0 - q.y)) * P.part.z;
  local = q * 2.0 - 1.0;
  if (k.kind.w > 2.5) { // coluna de fumaça: o retângulo fica na frente do volume, e o fragmento anda por dentro dele
    vec3 near = a - F.ahead.xyz * min(k.rect.z * 0.5, max(dot(a, F.ahead.xyz) - 2.0, 0.0)); // nunca atrás da câmera
    rel = near + r * local.x * k.rect.z * 0.75 + up * (k.uv.x * (q.y * 1.3 - 0.12)) + r * (k.base.x * r.x + k.base.y * r.z) * q.y * k.uv.x;
    back = rel - k.vel.xyz;
  } else if (k.kind.w > 1.5) { // risco entre dois pontos: vel guarda a outra ponta e a largura fica em rect.x
    vec3 b = k.vel.xyz - F.eye.xyz;
    vec3 dir = b - a, view = normalize((a + b) * 0.5);
    vec3 side = normalize(cross(dir, view) + vec3(1e-6)) * mix(k.rect.x, k.rect.y, q.y);
    rel = mix(a, b, q.y) + side * local.x;
    back = rel - vec3(k.kind.xy, 0); // risco: a velocidade vem em kind.xy
  } else {
    vec2 p = k.rect.xy + k.rect.zw * q;
    float sway = 0.0;
    if (k.kind.x > 0.0) { // o vento dobra o topo; a base não sai do lugar
      float h = max(p.y, 0.0), t = F.eye.w;
      float g = sin(t * 1.1 + k.at.x * 0.06 + k.at.z * 0.05) * 0.6 + sin(t * 2.7 + k.at.x * 0.31) * 0.28 + sin(t * 5.3 + k.at.x * 1.7 + k.at.z) * 0.12;
      sway = k.kind.x * F.wind.z * h * h / max(k.rect.w, 0.5) * (0.35 + g * 0.65);
    }
    vec2 w = vec2(p.x * co - p.y * s + sway, p.x * s + p.y * co);
    rel = a + r * w.x + up * w.y;
    float o = k.vel.w;
    float s2 = sin(k.at.w - o), c2 = cos(k.at.w - o);
    back = a - k.vel.xyz + r * (p.x * c2 - p.y * s2 + sway) + up * (p.x * s2 + p.y * c2);
  }
  now = F.vpNow * vec4(rel, 1);
  old = F.vpOld * vec4(back, 1);
  gl_Position = P.part.y > 1.5 ? F.sunFar * vec4(rel, 1) : P.part.y > 0.5 ? F.sunNear * vec4(rel, 1) : F.vp * vec4(rel, 1);
}
