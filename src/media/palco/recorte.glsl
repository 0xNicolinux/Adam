// Malha entre a câmera e quem ela segue: abre um círculo, com a borda desfeita em ruído que o acúmulo
// temporal alisa. A mesma conta vale na passada de profundidade e na de cor.
bool openAt(vec3 rel, vec2 pixel) {
  float d2 = dot(F.sight.xyz, F.sight.xyz), t = dot(rel, F.sight.xyz) / max(d2, 1e-4);
  if (F.sight.w <= 0.0 || t <= 0.0 || t >= 1.0) return false;
  float away = length(rel - F.sight.xyz * t) / max(t, 0.02);
  // Encostado em quem voa a rocha volta aos poucos, para o corte não terminar em degrau.
  float open = smoothstep(F.sight.w, F.sight.w * 0.62, away) * smoothstep(1.0, 0.93, t);
  return open > ign(pixel) * 0.98 + 0.01;
}
