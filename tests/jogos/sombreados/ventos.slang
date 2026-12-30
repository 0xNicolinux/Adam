// Contas que os outros arquivos dividem.
float gust(float3 at, float time) { return sin(at.x * 5 - time * 5) + 0.5 * sin(at.y * 4 + at.x * 8 - time * 7); }
