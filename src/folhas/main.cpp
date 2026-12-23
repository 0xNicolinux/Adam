// Comprime uma imagem do palco em BC7, com todas as reduções prontas: a placa lê o arquivo como
// está, com um quarto da memória. Quem chama é tools/folhas.py, que também compacta o resultado.
//   folhas cor|normal|material|chao ENTRADA.png SAIDA [COR.png]
#include "media/assets.hpp"
#include "third_party/bc7enc/bc7enc.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <iostream>
#include <vector>

using namespace adam;
using Texel = std::array<float, 4>;
struct Image {
  int w = 0, h = 0;
  std::vector<Texel> px;
  std::vector<float> mask; // quanto cada ponto vale na redução
  Texel &at(int x, int y) { return px[size_t(y * w + x)]; }
};
static float toLinear(float c) { return c <= .04045f ? c / 12.92f : std::pow((c + .055f) / 1.055f, 2.4f); }
static float toScreen(float c) { return c <= .0031308f ? c * 12.92f : 1.055f * std::pow(c, 1 / 2.4f) - .055f; }

// Os lados viram múltiplos de 8: um bloco tem 4, e o relevo pode ser gravado com metade do tamanho (--meia).
// O que sobra fica transparente.
static Image open(const fs::path &file) {
  const auto s = readPixels(file);
  Image i;
  i.w = (s->w + 7) / 8 * 8, i.h = (s->h + 7) / 8 * 8;
  i.px.resize(size_t(i.w * i.h));
  for (int y = 0; y < s->h; ++y) {
    const auto *p = static_cast<const Uint8 *>(s->pixels) + y * s->pitch;
    for (int x = 0; x < s->w; ++x)
      for (size_t c = 0; c < 4; ++c)
        i.at(x, y)[c] = float(p[size_t(x) * 4 + c]) / 255;
  }
  return i;
}
static Image half(const Image &a) {
  Image b;
  b.w = std::max(1, a.w / 2), b.h = std::max(1, a.h / 2);
  b.px.resize(size_t(b.w * b.h)), b.mask.resize(b.px.size());
  for (int y = 0; y < b.h; ++y)
    for (int x = 0; x < b.w; ++x) {
      Texel sum{}, even{};
      float weight = 0;
      for (int k = 0; k < 4; ++k) {
        const size_t from = size_t(std::min(y * 2 + k / 2, a.h - 1) * a.w + std::min(x * 2 + k % 2, a.w - 1));
        for (size_t c = 0; c < 4; ++c)
          sum[c] += a.px[from][c] * a.mask[from], even[c] += a.px[from][c] / 4;
        weight += a.mask[from];
      }
      const size_t to = size_t(y * b.w + x);
      for (size_t c = 0; c < 4; ++c)
        b.px[to][c] = weight > 0 ? sum[c] / weight : even[c];
      b.mask[to] = weight / 4;
    }
  return b;
}
static double covered(const Image &i, float by) {
  size_t n = 0;
  for (const auto &p : i.px)
    n += p[3] * by >= .5f;
  return double(n) / double(i.px.size());
}

int main(int argc, char **argv) try {
  check(argc >= 4, "uso: folhas cor|normal|material|chao ENTRADA.png SAIDA [COR.png]");
  const std::string kind = argv[1];
  const bool color = kind == "cor", ground = kind == "chao", normal = kind == "normal";
  check(color || ground || normal || kind == "material", "tipo desconhecido: " + kind);
  Image now = open(pathOf(argv[2]));
  now.mask.assign(now.px.size(), 1);
  if (argc > 4) { // normal e material só valem onde a figura existe
    const auto shape = open(pathOf(argv[4]));
    for (int y = 0; y < now.h; ++y) // o relevo pode ter outra resolução
      for (int x = 0; x < now.w; ++x)
        now.mask[size_t(y * now.w + x)] = shape.px[size_t(y * shape.h / now.h * shape.w + x * shape.w / now.w)][3];
  }
  if (color || ground)
    for (auto &p : now.px)
      for (size_t c = 0; c < 3; ++c)
        p[c] = toLinear(p[c]) * (color ? p[3] : 1);
  const double shown = color ? covered(now, 1) : 0;

  bc7enc_compress_block_init();
  bc7enc_compress_block_params how;
  bc7enc_compress_block_params_init(&how);
  bc7enc_compress_block_params_init_linear_weights(&how);
  how.m_uber_level = BC7ENC_MAX_UBER_LEVEL;
  how.m_mode17_partition_estimation_filterbank = false;

  Uint32 levels = 1;
  for (int side = std::max(now.w, now.h); side > 1; side /= 2)
    ++levels;
  std::ofstream out(pathOf(argv[3]), std::ios::binary);
  const Uint32 head[4]{Uint32(now.w), Uint32(now.h), levels, 0};
  out.write("ADAMBC7\1", 8).write(reinterpret_cast<const char *>(head), sizeof head);
  for (Uint32 level = 0; level < levels; ++level) {
    if (level)
      now = half(now);
    // Folhagem reduzida perde o que fica abaixo de meio alfa e some de longe: devolve a cobertura.
    float more = 1;
    if (color && level && shown > 0)
      for (float a = 1, b = 2.5f; b - a > .02f;) {
        more = (a + b) / 2;
        (covered(now, more) < shown ? a : b) = more;
      }
    for (int by = 0; by < now.h; by += 4)
      for (int bx = 0; bx < now.w; bx += 4) {
        Uint8 px[64], block[16];
        bool seen = false;
        for (int k = 0; k < 16; ++k) {
          const int x = std::min(bx + k % 4, now.w - 1), y = std::min(by + k / 4, now.h - 1);
          Texel p = now.at(x, y);
          seen |= now.mask[size_t(y * now.w + x)] > 0;
          if (normal && level) { // a média de duas normais é mais curta que elas
            const float u = p[0] * 2 - 1, v = p[1] * 2 - 1, n = std::max(1.f, std::sqrt(u * u + v * v));
            p[0] = u / n / 2 + .5f, p[1] = v / n / 2 + .5f;
          }
          if (color) {
            const float k2 = p[3] > 0 ? std::min(1.f, p[3] * more) / p[3] : 0;
            for (auto &c : p)
              c *= k2;
          }
          for (size_t c = 0; c < 4; ++c)
            px[size_t(k) * 4 + c] = Uint8(std::lround(255 * std::clamp((color || ground) && c < 3 ? toScreen(p[c]) : p[c], 0.f, 1.f)));
        }
        if (!seen) // fora da figura tanto faz: um bloco igual aos outros some na compactação
          for (int k = 0; k < 16; ++k)
            px[k * 4] = px[k * 4 + 1] = px[k * 4 + 2] = 128, px[k * 4 + 3] = 0;
        bc7enc_compress_block(block, px, &how);
        out.write(reinterpret_cast<const char *>(block), 16);
      }
  }
  check(out.good(), "não foi possível gravar " + std::string(argv[3]));
} catch (const std::exception &e) {
  std::cerr << "erro: " << e.what() << '\n';
  return 1;
}
