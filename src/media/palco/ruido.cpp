// Texturas de ruído do céu, do chão e das nuvens, calculadas ao abrir.
#include "interno.hpp"
#include "shaders.hpp"

namespace adam {
namespace {
float hash(int x, int y, int z) {
  Uint32 h = Uint32(x) * 374761393u + Uint32(y) * 668265263u + Uint32(z) * 2147483647u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return float((h ^ (h >> 16)) & 0xffffff) / float(0xffffff);
}
// Ruído de valor suave que se repete a cada `wrap` células.
float value(float x, float y, float z, int wrap, int seed) {
  const int ix = int(std::floor(x)), iy = int(std::floor(y)), iz = int(std::floor(z));
  auto s = [](float t) { return t * t * t * (t * (t * 6 - 15) + 10); };
  const float fx = s(x - float(ix)), fy = s(y - float(iy)), fz = s(z - float(iz));
  auto at = [&](int a, int b, int c) {
    auto w = [&](int v) { return ((v % wrap) + wrap) % wrap; };
    return hash(w(ix + a), w(iy + b), w(iz + c) + seed * 977);
  };
  auto l = [](float a, float b, float t) { return a + (b - a) * t; };
  return l(l(l(at(0, 0, 0), at(1, 0, 0), fx), l(at(0, 1, 0), at(1, 1, 0), fx), fy),
           l(l(at(0, 0, 1), at(1, 0, 1), fx), l(at(0, 1, 1), at(1, 1, 1), fx), fy), fz);
}
float worley(float x, float y, float z, int wrap, int seed) { // 1 no centro da célula
  const int ix = int(std::floor(x)), iy = int(std::floor(y)), iz = int(std::floor(z));
  float best = 9;
  auto w = [&](int v) { return ((v % wrap) + wrap) % wrap; };
  for (int c = -1; c <= 1; ++c)
    for (int b = -1; b <= 1; ++b)
      for (int a = -1; a <= 1; ++a) {
        const int p = w(ix + a), q = w(iy + b), r = w(iz + c) + seed * 131;
        const float dx = float(ix + a) + hash(p, q, r) - x, dy = float(iy + b) + hash(p, q, r + 7001) - y,
                    dz = float(iz + c) + hash(p, q, r + 15013) - z;
        best = std::min(best, dx * dx + dy * dy + dz * dz);
      }
  return 1 - std::min(1.f, std::sqrt(best));
}
} // namespace
void Stage::Impl::makeNoise() {
  constexpr int n = 512, d = 96;
  std::vector<float> a(n * n), b(n * n);
  parallel(n, [&](int y) {
    for (int x = 0; x < n; ++x) {
      float p = 0, q = 0, amp = .5f;
      for (int o = 0; o < 6; ++o, amp /= 2) {
        const int f = 5 << o;
        const float k = float(f) / n;
        p += amp * value(float(x) * k, float(y) * k, .5f, f, o);
        q += amp * value(float(x) * k, float(y) * k, .5f, f, o + 20);
      }
      a[size_t(y * n + x)] = std::clamp((p - .5f) * 1.5f + .5f, 0.f, 1.f);
      b[size_t(y * n + x)] = std::clamp((q - .5f) * 1.5f + .5f, 0.f, 1.f);
    }
  });
  std::vector<Uint8> px(n * n * 4);
  for (int y = 0; y < n; ++y)
    for (int x = 0; x < n; ++x) {
      auto at = [&](int u, int v) { return b[size_t(((v + n) % n) * n + (u + n) % n)]; };
      auto *p = &px[size_t((y * n + x) * 4)];
      auto to = [](float v) { return Uint8(std::lround(std::clamp(v, 0.f, 1.f) * 255)); };
      p[0] = to(a[size_t(y * n + x)]), p[1] = to(at(x, y));
      p[2] = to(.5f + (at(x + 1, y) - at(x - 1, y)) * 7), p[3] = to(.5f + (at(x, y + 1) - at(x, y - 1)) * 7);
    }
  constexpr Uint32 use = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
  noise = texture(SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, n, n, use, 10);
  upload(noise, px.data(), 4, n, n, 0, true);
  std::vector<Uint8> vol(size_t(d * d * d * 2));
  parallel(d, [&](int z) {
    for (int y = 0; y < d; ++y)
      for (int x = 0; x < d; ++x) {
        const float u = float(x) / d, v = float(y) / d, w_ = float(z) / d;
        float perlin = 0, amp = .55f;
        for (int o = 0; o < 4; ++o, amp *= .5f)
          perlin += amp * value(u * float(4 << o), v * float(4 << o), w_ * float(4 << o), 4 << o, o + 40);
        const float c = worley(u * 4, v * 4, w_ * 4, 4, 1) * .625f + worley(u * 8, v * 8, w_ * 8, 8, 2) * .25f +
                        worley(u * 16, v * 16, w_ * 16, 16, 3) * .125f;
        const float e = worley(u * 6, v * 6, w_ * 6, 6, 4) * .6f + worley(u * 12, v * 12, w_ * 12, 12, 5) * .4f;
        // Perlin dilatado por Worley: massas redondas, com vãos.
        const float base = std::clamp((perlin - (c - 1) * .5f - .28f) / 1.05f, 0.f, 1.f);
        auto *p = &vol[size_t(((z * d + y) * d + x) * 2)];
        p[0] = Uint8(std::lround(base * 255)), p[1] = Uint8(std::lround(std::clamp(e, 0.f, 1.f) * 255));
      }
  });
  shape = texture(SDL_GPU_TEXTUREFORMAT_R8G8_UNORM, d, d, SDL_GPU_TEXTUREUSAGE_SAMPLER, 1, d, SDL_GPU_TEXTURETYPE_3D);
  upload(shape, vol.data(), 2, d, d, 0, false, d);
  areaMap = texture(SDL_GPU_TEXTUREFORMAT_R8G8_UNORM, 160, 560, SDL_GPU_TEXTUREUSAGE_SAMPLER);
  upload(areaMap, smaaTables, 2, 160, 560);
  searchMap = texture(SDL_GPU_TEXTUREFORMAT_R8_UNORM, 64, 16, SDL_GPU_TEXTUREUSAGE_SAMPLER);
  upload(searchMap, smaaTables + 160 * 560 * 2, 1, 64, 16);
}
} // namespace adam
